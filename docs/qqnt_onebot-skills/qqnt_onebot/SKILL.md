---
name: qqnt_onebot
description: Overview of qqnt_onebot CLI workflows, layered help, global options, and topics.
---

# qqnt_onebot

DeepSuki QQNT OneBot 11 server and management CLI. Passing no subcommand runs the server with the same options as `run`.

## Workflow

1. Create config: `qqnt_onebot config init config.json`
2. Configure endpoints: `qqnt_onebot endpoint list -c config.json`
3. Validate config: `qqnt_onebot config check config.json`
4. Start server: `qqnt_onebot run -c config.json`
5. Control live instance: `qqnt_onebot control status`

## Global Options

- `--config <path>` (`-c`) -- Load or manage JSON configuration file.

## Server Options (also accepted by `run`)

- Config: `--init-config <path>`, `--check-config`.
- Sign: `--sign-url <url>`, `--sign-api-key <key>`.
- Account: `--platform <p>`, `--device-name <name>`, `--keystore <path>`, `--no-auto-login`, `--defer-login`.
- QR: `--qr-file <path>`, `--qr-style <style>`, `--keep-qr`, `--qr-ascii`, `--qr-no-color`, `--qr-color`, `--no-auto-refresh`.
- Endpoints (more): `--host <ip>`, `--http-port <port>`, `--ws-port <port>`, `--share-port`, `--no-http`, `--no-ws`, `--token <token>`, `--post-format <fmt>`, `--reverse-ws <url>`, `--webhook <url>`, `--webhook-secret <secret>`, `--heartbeat-ms <n>`, `--no-heartbeat`.
- Behavior (more): `--suki-command`, `--no-suki-command`, `--auto-save-flash`, `--no-auto-save-flash`, `--flash-save-dir <dir>`.
- Management (more): `--mgmt-host <host>`, `--mgmt-port <port>`, `--mgmt-token <token>`.
- Protocol & timers (expert): `--msf-host <host>`, `--msf-port <port>`, `--proxy <host:port>`, `--guid <hex>`, `--max-refresh <n>`, `--qr-lifetime <sec>`, `--qr-poll-interval <sec>`, `--sso-heartbeat <sec>`.

## Examples

```
qqnt_onebot --config config.json
qqnt_onebot --check-config -c config.json
qqnt_onebot --agent-skill-doc configuration
```

## Notes

- Default `--help` shows common items; pass `--help --all` for `more` and `--help --all --expert` for `expert`.
- See `qqnt_onebot --agent-skill-doc configuration` for config schema and env vars.
