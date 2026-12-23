#!/bin/sh
# Install a verified native Linux mcpp under a caller-owned directory.
set -eu
mkdir -p "$1"
cd "$1"
url=https://github.com/mcpp-community/mcpp/releases/latest/download
archive=mcpp-openkal-bundle.tar.gz
curl -fsSLO --retry 3 "$url/$archive"
curl -fsSLO --retry 3 "$url/$archive.sha256"
expected=$(awk '{print $1}' "$archive.sha256")
actual=$(sha256sum "$archive" | cut -d' ' -f1)
test "$expected" = "$actual" || {
    echo "mcpp bundle SHA-256 mismatch: expected $expected, got $actual" >&2
    exit 1
}
tar xzf "$archive" --strip-components=1
rm "$archive" "$archive.sha256"
bin/mcpp --version
bin/mcpp self config --mirror GLOBAL

# mcpp maps implicit managed GCC to musl on ARM64. Present the native distro
# GCC (also used for Trantor) as a compiler tree with its host runtime.
arch=$(uname -m)
if [ "$arch" = aarch64 ] || [ "${2:-}" = --native ]; then
    # The build.mcpp host sub-build does not inherit the target sysroot flag.
    # Configure both in this isolated CI/image home, never in the user's home.
    # Debian splits the kernel UAPI across two include roots. Expose only
    # the kernel headers, never the distro libc ahead of the host sysroot.
    mkdir -p native/uapi
    ln -s /usr/include/linux /usr/include/asm-generic "/usr/include/$(${CXX:-g++} -print-multiarch)/asm" native/uapi/
    cat >> config.toml <<CONFIG

[target.${arch}-linux-gnu]
sysroot = "glibc@system"
[target.${arch}-linux-gnu.layers]
kernel-abi = { path = "$PWD/native/uapi" }
CONFIG
    mkdir -p native/bin native/lib64
    ln -s "$(command -v "${CXX:-g++}")" native/bin/g++
    ln -s "$(command -v "${CC:-gcc}")" native/bin/gcc
    for tool in ar ranlib nm objcopy strip as; do
        ln -s "$(command -v "$tool")" "native/bin/$tool"
    done
    ln -s /usr/include native/include
    for lib in libstdc++.so.6 libgcc_s.so.1; do
        libpath=$(native/bin/g++ -print-file-name="$lib")
        test -f "$libpath"
        ln -s "$libpath" "native/lib64/$lib"
    done
fi
