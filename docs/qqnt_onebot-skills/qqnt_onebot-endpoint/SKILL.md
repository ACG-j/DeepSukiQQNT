---
name: qqnt_onebot-endpoint
description: List, add, update, toggle, or remove OneBot 11 endpoints in config.json.
---

# qqnt_onebot endpoint

Manages entries under `onebot.endpoints` with validation and secret redaction.

## Subcommands

- `list` (alias `ls`) -- List configured endpoints.
  - `--json` -- Emit sanitized JSON.
- `add <name>` -- Add a new endpoint.
  - `--type <type>` -- `http`, `ws`, `http_ws`, `reverse_ws`, `reverse_http`.
  - `--disabled` -- Create the endpoint disabled.
- `set <name>` -- Modify an existing endpoint.
  - `--enable`, `--disable` -- Enable or disable endpoint.
  - `--enable-heartbeat`, `--no-report-self` -- Override flags.
  - `--clear-token`, `--clear-webhook-secret` -- Clear saved secrets.
- `enable <name>` -- Enable an endpoint.
- `disable <name>` -- Disable an endpoint.
- `remove <name>` (alias `rm`) -- Remove an endpoint.

## Shared Endpoint Options (`add` and `set`)

- `--host <ip>`, `--port <port>`, `--url <url>`.
- `--token <token>`, `--webhook-secret <secret>`.
- `--post-format <fmt>` -- `array`, `cq`, `string`.
- `--heartbeat-ms <ms>`, `--reconnect-ms <ms>`.
- `--no-heartbeat`, `--report-self`.

## Examples

```
qqnt_onebot endpoint list
qqnt_onebot endpoint add main --type http --port 5700
```

## Notes

- Non-loopback `http`/`ws`/`http_ws` listeners require an `access_token`.

## Related

- `qqnt_onebot config` -- Create or validate config.json.
- `qqnt_onebot run` -- Start serving configured endpoints.
