---
name: qqnt_onebot-device
description: Inspect or regenerate virtual device identity stored in config.json.
---

# qqnt_onebot device

Level: `more`. Manages platform, device name, and 16-byte GUID.

## Subcommands

- `show` -- Show platform, device name, GUID, and keystore path.
  - `--json` -- Emit JSON.
- `regen-guid` -- Generate a new random 16-byte GUID and save it.
  - `--yes` (`-y`) -- Confirm changing device identity.

## Examples

```
qqnt_onebot device show
qqnt_onebot device regen-guid --yes
```

## Related

- `qqnt_onebot config` -- Edit other `qq.*` settings.
- `qqnt_onebot keystore` -- Inspect or clear saved login tickets.
