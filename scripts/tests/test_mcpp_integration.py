#!/usr/bin/env python3
"""Run the QQNT Python suites against a single mcpp build's artifacts."""

import json
import os
from pathlib import Path
import subprocess
import sys

TESTS = Path(__file__).resolve().parents[2] / 'qqnt/tests'


def run(suite, artifact):
    command = [sys.executable, str(TESTS / f'test_{suite}_integration.py')]
    env = os.environ | artifact['launch']['env']
    if suite == 'management':
        env['QQNT_ONEBOT_BIN'] = artifact['path']
    else:
        command.append(artifact['path'])
    subprocess.run(command, env=env, check=True)


if __name__ == '__main__':
    # Progress events precede the final build result in mcpp's JSON stream.
    result = json.loads(Path(sys.argv[1]).read_text(encoding='utf-8').splitlines()[-1])
    artifacts = {item['name']: item for item in result['data']['artifacts']}
    run('probe', artifacts['qqnt_probe'])
    run('config', artifacts['qqnt_onebot'])
    run('onebot_message', artifacts['qqnt_onebot'])
    run('management', artifacts['qqnt_onebot'])
