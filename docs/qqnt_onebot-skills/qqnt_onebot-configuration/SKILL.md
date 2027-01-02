---
name: qqnt_onebot-configuration
description: Configuration file layout, environment variables, and secret handling.
---

# qqnt_onebot configuration

`config.json` defaults to `./config.json` unless `--config` (`-c`) or a positional path is given.

## Sections

- `onebot.endpoints` -- Array of `http`, `ws`, `http_ws`, `reverse_ws`, or `reverse_http` entries.
- `qq` -- `platform`, `device_name`, `guid`, `keystore`, `auto_login`, `sign_url`, `sign_api_key`, `msf_host`, `msf_port`, `proxy`, `suki_command`, `auto_save_flash`, `flash_save_dir`, `qr_lifetime_seconds`, `qr_poll_interval_seconds`, `heartbeat_seconds`.
- `qr` -- `file`, `keep_file`, `style`, `auto_refresh`, `max_refresh`.

## Environment Variables

- `DEEPSUKI_QSIGN_API_TOKEN` -- Overrides `qq.sign_api_key` and `--sign-api-key`.
- `DEEPSUKI_QQNT_MANAGEMENT_HOST` -- Default host for the management HTTP API.
- `DEEPSUKI_QQNT_MANAGEMENT_PORT` -- Default port for the management HTTP API.
- `DEEPSUKI_QQNT_MANAGEMENT_TOKEN` -- Bearer token for the management HTTP API.

## Security Rules

- Non-loopback forward OneBot listeners (`http`, `ws`, `http_ws`) require an `access_token`.
- `config show`, `config get qq.sign_api_key`, and `endpoint list` redact secrets.
- Do not commit `config.json`, `keystore.json`, tokens, or `qrcode.png`.
