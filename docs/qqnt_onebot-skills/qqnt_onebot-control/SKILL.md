---
name: qqnt_onebot-control
description: Control a running qqnt_onebot instance through its management HTTP API.
---

# qqnt_onebot control

Sends authenticated requests to the management listener of a live `qqnt_onebot`.

## Subcommands

- `capabilities` -- Show management API version and capabilities.
- `status` -- Show login state, online flag, and active sign URL.
  - `--json` -- Emit JSON.
- `logs` -- Fetch recent redacted session events.
  - `--limit <n>` -- Max trailing entries to print (default `50`).
  - `--json` -- Emit JSON.
- `login` -- Start QR login when idle or expired.
- `logout` -- Log out and remove saved credentials.
  - `--no-login` -- Do not start a new QR login immediately.
- `qr` -- Download the active login QR code PNG.
  - `--output <path>` (`-o`) -- Output PNG path (default `qrcode.png`).
- `suki [state]` -- Inspect or toggle `#suki` (`on` or `off`).

## Shared Management Options

- `--mgmt-url <url>` -- Management API base URL.
- `--mgmt-host <host>` -- Management API host (default `127.0.0.1`).
- `--mgmt-port <port>` -- Management API port (default `6098`).
- `--mgmt-token <token>` -- Management bearer token (env overrides).

## Examples

```
qqnt_onebot control status
qqnt_onebot control qr -o qrcode.png
```

## Related

- `qqnt_onebot run` -- Start the server and management listener.
- `qqnt_onebot config` -- Configure defaults offline.
