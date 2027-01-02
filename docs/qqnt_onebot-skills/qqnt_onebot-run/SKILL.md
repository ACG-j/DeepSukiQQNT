---
name: qqnt_onebot-run
description: Start the OneBot 11 server or validate/initialize a config file.
---

# qqnt_onebot run

Runs the OneBot 11 server (also the default when no subcommand is given).

## Options

### Common
- `--config <path>` (`-c`) -- JSON configuration file path.
- `--init-config <path>` -- Write template JSON config and exit.
- `--check-config` -- Validate configuration and exit.
- `--sign-url <url>` -- qsign endpoint URL.
- `--sign-api-key <key>` -- qsign API key (env overrides).
- `--platform <p>` -- `linux-latest`, `windows-latest`, `linux`, `windows`, `macos`.
- `--device-name <name>` -- Virtual device name.
- `--keystore <path>` -- Login ticket file path.
- `--no-auto-login` -- Ignore saved keystore and show QR code.
- `--defer-login` -- Wait for management request before QR login.
- `--qr-file <path>` -- Output QR PNG path.
- `--qr-style <style>` -- Terminal QR style: `color`, `plain`, `ascii`.

### More
- Endpoints: `--host <ip>`, `--http-port <port>`, `--ws-port <port>`, `--share-port`, `--no-http`, `--no-ws`, `--token <token>`, `--post-format <fmt>`, `--reverse-ws <url>`, `--webhook <url>`, `--webhook-secret <secret>`, `--heartbeat-ms <n>`, `--no-heartbeat`.
- Behavior: `--suki-command`, `--no-suki-command`, `--auto-save-flash`, `--no-auto-save-flash`, `--flash-save-dir <dir>`.
- QR: `--keep-qr`, `--qr-ascii`, `--qr-no-color`, `--qr-color`, `--no-auto-refresh`.
- Management: `--mgmt-host <host>`, `--mgmt-port <port>`, `--mgmt-token <token>`.

### Expert
- `--msf-host <host>`, `--msf-port <port>`, `--proxy <host:port>`, `--guid <hex>`.
- `--max-refresh <n>`, `--qr-lifetime <sec>`, `--qr-poll-interval <sec>`, `--sso-heartbeat <sec>`.

## Examples

```
qqnt_onebot run -c config.json
qqnt_onebot run -c config.json --defer-login
```

## Notes

- When `onebot.endpoints` is configured in JSON, legacy CLI endpoint flags are rejected.

## Related

- `qqnt_onebot config` -- Create and validate config.json.
- `qqnt_onebot endpoint` -- Manage OneBot 11 endpoints in config.json.
- `qqnt_onebot control` -- Control a running instance via management API.
