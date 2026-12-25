#!/usr/bin/env python3
"""Compile, link and run the pure C QQNT consumer from one native mcpp build report."""

import argparse
import json
import os
from pathlib import Path
import platform
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def run(report: Path) -> None:
    # mcpp emits progress events before its final build result.
    with report.open(encoding='utf-8') as stream:
        last = ''
        for line in stream:
            if line.strip():
                last = line
    result = json.loads(last)
    if result.get('kind') != 'mcpp.build' or result['data']['status'] != 'ok':
        raise ValueError('expected a successful mcpp build report')
    data = result['data']
    config = data['configuration']
    if config['profile'] != 'release':
        raise ValueError('expected a release build report')
    triple = config['triple']
    host = platform.machine().lower()
    if sys.platform == 'linux' and host in {'x86_64', 'aarch64'}:
        native_targets = (f'{host}-linux-gnu', f'{host}-unknown-linux-gnu')
    elif sys.platform == 'win32' and host in {'amd64', 'x86_64'}:
        native_targets = ('x86_64-windows-gnu', 'x86_64-w64-windows-gnu', 'x86_64-w64-mingw32')
    elif sys.platform == 'win32' and host in {'arm64', 'aarch64'}:
        native_targets = ('aarch64-windows-gnu', 'aarch64-w64-windows-gnu', 'aarch64-w64-mingw32')
    else:
        raise ValueError(f'unsupported native ABI consumer host {sys.platform}/{host}, target {triple}')
    if triple not in native_targets:
        raise ValueError(f"expected {' or '.join(native_targets)}, got target {triple}")

    artifacts = {item['name']: item for item in data['artifacts']}
    static = artifacts['deepsuki_qqnt']
    archive = Path(static['path'])
    if static['kind'] != 'static' or not archive.is_file():
        raise ValueError(f'missing mcpp deepsuki_qqnt static archive: {archive}')

    # Use mcpp's selected compiler, sysroot, linker and C++ runtime.
    contract_path = Path(config['outputDir']) / 'mcpp-contract.json'
    contract = json.loads(contract_path.read_text(encoding='utf-8'))
    if contract['dialect'] not in {'gnu', 'clang'} or contract['target'] not in native_targets:
        raise ValueError(f'wrong toolchain contract for {triple}: {contract_path}')
    cc = contract['compile']['c']
    linker = contract['link']

    # With the system loader the launch environment can be empty. Mirror the
    # explicit prefixes or native SKP_Silk_SDK installation selected by build.mcpp.
    launch_env = artifacts['qqnt_onebot']['launch']['env']
    prefixes = os.getenv('DEEPSUKI_MCPP_PREFIX') or str(ROOT / 'build/mcpp-deps')
    prefix_dirs = [str(Path(p) / lib) for p in prefixes.split(';') if p for lib in ('lib', 'lib64')]
    prefix_dirs.extend(launch_env.get('LD_LIBRARY_PATH', '').split(os.pathsep))
    windows = sys.platform == 'win32'
    system_dirs = [] if windows else ['/usr/local/lib', f'/usr/lib/{triple}', '/usr/lib64', '/usr/lib']
    search_dirs = dict.fromkeys(path for path in prefix_dirs + system_dirs if path)
    # mcpp compiles compat.* dependencies into obj/compat_* under outputDir and
    # links them directly into the executables rather than into separate .a files.
    obj_root = Path(config['outputDir']) / 'obj'
    compat_objs = sorted(
        p for name in ('compat_trantor', 'compat_openssl', 'compat_zlib', 'compat_c-ares', 'compat_silk-codec')
        if (obj_root / name).is_dir()
        for p in (obj_root / name).rglob('*.o')
    )
    if not compat_objs:
        raise ValueError(f'missing mcpp-built compat.* objects under {obj_root}')
    libraries = []
    if windows:
        libraries.extend(['-static', '-lws2_32', '-liphlpapi', '-lrpcrt4', '-lcrypt32', '-lsecur32', '-lbcrypt', '-ladvapi32'])
    else:
        libraries.append('-pthread')
        if os.getenv('DEEPSUKI_MCPP_DISTRIBUTE'):
            if 'clang' in Path(linker['program']).name or contract.get('cxxStdlib') == 'libc++' or contract['dialect'] == 'clang':
                libraries.extend(['-nostdlib++', '--unwindlib=none', '-Wl,-Bstatic', '-lc++', '-lc++abi', '-lunwind', '-Wl,-Bdynamic'])
            else:
                libraries.extend(['-static-libstdc++', '-static-libgcc'])

    with tempfile.TemporaryDirectory(prefix='qqnt-mcpp-abi-') as tmp:
        work = Path(tmp)
        obj = work / 'native_consumer.o'
        compat_rsp = work / 'compat_objs.rsp'
        compat_lib = work / 'libqqnt_compat_deps.a'
        exe = work / ('qqnt_c_consumer.exe' if windows else 'qqnt_c_consumer')
        compat_rsp.write_text('\n'.join(f'"{p.as_posix()}"' for p in compat_objs) + '\n', encoding='utf-8')
        subprocess.run([linker['archiver'], 'rcs', str(compat_lib), f'@{compat_rsp}'], cwd=work, check=True)
        subprocess.run([
            cc['program'], *cc['args'], '-std=c17', '-Wall', '-Wextra', '-pedantic-errors', '-Werror',
            '-I', str(ROOT / 'qqnt/include'), '-c', str(ROOT / 'qqnt/tests/native_consumer.c'), '-o', str(obj),
        ], cwd=work, check=True)
        subprocess.run([
            linker['program'], *linker['args'], str(obj), str(archive), str(compat_lib),
            *(f'-L{path}' for path in search_dirs),
            *(() if windows else (f'-Wl,-rpath,{path}' for path in search_dirs)),
            *([] if windows else ['-Wl,--disable-new-dtags']),
            *libraries, '-o', str(exe),
        ], cwd=work, check=True)
        subprocess.run([str(exe)], cwd=work, env=os.environ | launch_env, check=True, timeout=15)
    print(f'PASS: pure C17 QQNT consumer against the mcpp static archive ({triple})')


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('report', type=Path, help='JSONL from mcpp build --release --strict --message-format json')
    args = parser.parse_args()
    try:
        run(args.report)
    except subprocess.CalledProcessError as exc:
        print(f'FAIL: {Path(exc.cmd[0]).name} exited with status {exc.returncode}', file=sys.stderr)
        return 1
    except subprocess.TimeoutExpired:
        print('FAIL: pure C consumer exceeded the 15-second timeout', file=sys.stderr)
        return 1
    except (KeyError, OSError, ValueError) as exc:
        print(f'FAIL: {exc}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
