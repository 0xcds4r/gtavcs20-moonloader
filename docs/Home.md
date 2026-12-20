---
title: VCS20 MoonLoader
---

# VCS20 MoonLoader

Documentation languages:

- [English]({{ '/en/' | relative_url }})
- [Русский]({{'/ru/' | relative_url }})
- [SCM Commands Reference]({{ '/scm/' | relative_url }})
- [Script Signing Tool]({{ '/tools/sign.html' | relative_url }})
- [Voice AI Assistant (GitHub)](https://github.com/0xcds4r/gtavcs20-moonloader/tree/main/assistant)

## Example script

See [`examples/example.lua`](https://github.com/0xcds4r/gtavcs20-moonloader/blob/main/examples/example.lua) — empty handlers for every event and a LuaJIT FFI example in `main()`.

Current version: `1.7.6`.

## Security

Script sandbox, RSA signatures (including multiple author keys via `trusted_keys` or `scripts/keys/*.pub`), dangerous API warnings and AI Bridge token auth are configured in `scripts/moonloader_security.ini`. Sign scripts with the [browser tool]({{ '/tools/sign.html' | relative_url }}). See the [Russian](https://github.com/0xcds4r/gtavcs20-moonloader/blob/main/docs/ru/index.md) or [English](https://github.com/0xcds4r/gtavcs20-moonloader/blob/main/docs/en/index.md) documentation.
