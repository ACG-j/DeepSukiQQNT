---
name: qqnt_onebot-keystore
description: Inspect or clear saved login tickets (keystore.json).
---

# qqnt_onebot keystore

Level: `more`. Displays non-secret metadata or deletes the saved ticket file.

## Subcommands

- `status` -- Show keystore metadata without exposing secrets.
  - `--path <path>` -- Explicit keystore file path.
  - `--json` -- Emit JSON.
- `clear` -- Remove the saved keystore file.
  - `--path <path>` -- Explicit keystore file path.
  - `--yes` (`-y`) -- Confirm deleting the keystore.

## Examples

```
qqnt_onebot keystore status
qqnt_onebot keystore clear --yes
```

## Related

- `qqnt_onebot device` -- Inspect or regenerate device GUID.
- `qqnt_onebot control` -- Log out from a running instance.
- `qqnt_onebot config` -- Change `qq.keystore`.
