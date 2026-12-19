# GTA Vice City Stories 20th Anniversary Edition — MoonLoader

MoonLoader-style Lua scripting plugin for **GTA Vice City Stories 20th Anniversary Edition** (PC, x64), built on top of the [gtavcs20-plugin-loader](https://github.com/0xcds4r/gtavcs20-plugin-loader) API v3.

LuaJIT scripts, all 1314 VCS SCM commands, MoonLoader-style game API, ImGui overlay and a built-in F1 console with a Lua editor.

## Documentation / Документация

- [English README](README.en.md)
- [Русский README](README.ru.md)
- GitHub Pages: [English](https://0xcds4r.github.io/gtavcs20-moonloader/en/) · [Русский](https://0xcds4r.github.io/gtavcs20-moonloader/ru/)
- Sources: [`docs/en/index.md`](docs/en/index.md) · [`docs/ru/index.md`](docs/ru/index.md)

## Screenshots / Скриншоты

| Console (F1) | Scripts |
| --- | --- |
| ![Console](docs/screenshots/console.png) | ![Scripts](docs/screenshots/scripts.png) |
| **Editor** | **Live Edit** |
| ![Editor](docs/screenshots/editor.png) | ![Live Edit](docs/screenshots/liveedit.png) |

## Quick start

1. [Install the plugin loader](https://github.com/0xcds4r/gtavcs20-plugin-loader/releases/latest) into the game directory.
2. Copy `moonloader.dll` into `<game>/plugins/`.
3. Put `.lua` scripts into `<game>/scripts/`.
4. Launch the game; logs are written to `<game>/scripts/moonloader.log`.

```lua
script_name("My Script")

function main()
    while true do
        wait(1000)
        if isPlayerPlaying() then
            local x, y, z = getPlayerPos()
            print(string.format("player: %.1f %.1f %.1f", x, y, z))
        end
    end
end
```

```sh
git clone --recursive https://github.com/0xcds4r/gtavcs20-moonloader.git
cd gtavcs20-moonloader
make -j8
make install GAME_DIR=/path/to/GTAVCS20
```

## License

LuaJIT 2.1 and Dear ImGui 1.92 are MIT-licensed and vendored in `third_party/`. See [LICENSE](LICENSE).
