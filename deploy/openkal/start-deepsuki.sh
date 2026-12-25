#!/bin/sh
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
DATA_DIR="$SCRIPT_DIR/data"
CONFIG_FILE="$DATA_DIR/config.json"
OKRUN="${OKRUN:-$SCRIPT_DIR/okrun}"
BUNDLE="${BUNDLE:-$SCRIPT_DIR/qqnt_onebot.okb}"

mkdir -p "$DATA_DIR"

if [ ! -x "$OKRUN" ]; then
    if command -v okrun >/dev/null 2>&1; then
        OKRUN=$(command -v okrun)
    else
        echo "[error] okrun not found at $OKRUN or in PATH" >&2
        exit 1
    fi
fi

if [ ! -f "$BUNDLE" ]; then
    echo "[error] qqnt_onebot.okb not found at $BUNDLE" >&2
    exit 1
fi

if [ ! -f "$CONFIG_FILE" ]; then
    echo "[init] creating default config at $CONFIG_FILE"
    "$OKRUN" "$BUNDLE" --init-config "$CONFIG_FILE"
fi

if command -v open >/dev/null 2>&1; then
    open "http://127.0.0.1:6099" >/dev/null 2>&1 || true
fi

echo "[start] starting DeepSukiQQNT (OpenKal)..."
exec "$OKRUN" "$BUNDLE" --config "$CONFIG_FILE" "$@"
