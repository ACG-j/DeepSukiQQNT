---
name: qqnt_onebot-config
description: Create, inspect, validate, and edit qqnt_onebot JSON configuration.
---

# qqnt_onebot config

Manages `config.json` with atomic writes and secret redaction on display.

## Subcommands

- `init [path]` -- Write a template config file.
  - `--force` (`-f`) -- Overwrite an existing file.
  - `--platform <p>` -- QQ client profile.
  - `--device-name <name>` -- Virtual device name.
  - `--sign-url <url>` -- Initial qsign endpoint URL.
  - `--guid <hex>` -- Fixed 16-byte device GUID in hex.
- `check [path]` -- Validate configuration without connecting.
- `show` -- Print sanitized configuration summary.
  - `--json` -- Emit sanitized JSON.
- `get <key>` -- Read a single setting (`<section>.<field>` or `onebot.endpoints`).
- `set <key> <value>` -- Set and validate a `qq.*` or `qr.*` setting (`random` allowed for `qq.guid`).
- `unset <key>` -- Remove a `qq.*` or `qr.*` setting.

## Examples

```
qqnt_onebot config init config.json
qqnt_onebot config check config.json
qqnt_onebot config show --json
```

## Related

- `qqnt_onebot endpoint` -- Manage `onebot.endpoints` entries.
- `qqnt_onebot device` -- Inspect or regenerate device GUID.
- `qqnt_onebot run` -- Start the server with the configured file.
