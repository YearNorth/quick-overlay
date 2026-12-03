# QuickOverlay for OBS Studio

[Italiano](README.it.md)

Data-driven titles and overlays for live events, inside OBS Studio: lower thirds, speaker names, next-up cards, audience questions, banners and logos, driven by a rundown and put on air with **TAKE**.

<img src="docs/images/quickoverlay-editor.png" alt="The QuickOverlay template Editor in OBS: layers on the left, live preview of a lower third on the right" width="800">

- **Rundown**: one row per title, typed in or imported from CSV, Excel or a Google Sheets link. Corrections you make stay when the source is read again.
- **Templates and themes**: templates made of text, colour and image layers with `{fields}`; themes give colours, fonts and logo, so changing the theme restyles every title. Seven preset templates and six preset themes.
- **TAKE, Continue, Clear**: TAKE puts the selected title on air and moves to the next; titles can have several steps, each with its own time, and go out by themselves after the last one.
- **Native OBS sources**, no browser source and no external app: it works offline. The transition between titles is the one chosen in OBS, [FlyingLayers](https://github.com/YearNorth/flying-layers) included.
- **OBS hotkeys** for TAKE, Continue, Clear, next and previous.
- **Remote control** through obs-websocket, which comes with OBS: Bitfocus Companion or a script can prepare, TAKE, Continue, Clear and read the rundown ([requests and event](docs/INTEGRATION.md#remote-control-obs-websocket)). Whoever has the obs-websocket password can put titles on air.
- Works on its own; with [EasyMatrix](https://github.com/YearNorth/easy-matrix) the titles go only to the outputs whose scene contains them.

Requires OBS Studio 33.0.1 on macOS (Apple Silicon) or Windows (x64, or ARM64 with native ARM64 OBS).

QuickOverlay is **free and open source** (GPL-2.0-or-later), with no account or activation. If it is useful to you, you can support its development with an optional payment on [yearnorth.com](https://yearnorth.com/en/quick-overlay#get-plugin) or on [Buy Me a Coffee](https://buymeacoffee.com/yearnorth): nothing changes in the plugin.

## Download

Get the latest version from [Releases](https://github.com/YearNorth/quick-overlay/releases/latest):

| System | File |
| --- | --- |
| macOS, Apple Silicon | `QuickOverlay-<version>-macOS-arm64.zip` |
| Windows x64 (also Windows on ARM with OBS x64) | `QuickOverlay-<version>-Windows-x64.zip` |
| Windows on ARM with native ARM64 OBS | `QuickOverlay-<version>-Windows-arm64.zip` |

`SHA256SUMS.txt` lists the checksums of the downloads; it is not a digital signature. There is no package for Intel Macs or Linux.

## Install

**macOS.** Close OBS, then copy `quick-overlay.plugin` into `~/Library/Application Support/obs-studio/plugins/`. The package has an ad hoc signature and is not notarized: if macOS blocks it, open **System Settings → Privacy & Security** and choose **Open Anyway**, or run `xattr -cr` on `quick-overlay.plugin`.

**Windows.** Close OBS, then copy the `quick-overlay` folder into `C:\ProgramData\obs-studio\plugins\`, so that `C:\ProgramData\obs-studio\plugins\quick-overlay\bin\64bit\quick-overlay.dll` exists. For portable OBS use the `plugins` folder in its root. The DLL has no Authenticode signature.

Restart OBS and open **Docks → QuickOverlay**.

## Usage

1. Add the **QuickOverlay** source (Sources → + → QuickOverlay) to the scenes where titles should appear. It is as large as the canvas.
2. Open the **Rundown** from the dock and add rows, or import a list. Each row has its style (template) and theme.
3. Select a row in the dock: it is ready. Press **TAKE** to put it on air; **Continue** goes to the next step, **Clear** takes it out.
4. Change the look in the **Editor**: templates, layers, themes and the duration of each step, with a live preview drawn by OBS.

The full guide is in [English](docs/GUIDE_EN.md) and [Italian](docs/GUIDA_IT.md).

| Dock | What it does |
| --- | --- |
| Step and time (top left) | The step on air and the time left before the next step or the exit |
| Rundown list | What can go on air: red dot on air, orange dot ready. Drag to reorder, double click to edit the row |
| Previous / Next | Choose the next TAKE |
| **TAKE** | Put the selected title on air and move to the next one. On the title already on air it applies the changes made since (style, theme, texts, steps) |
| Continue | Next step; after the last one the graphic goes out |
| Clear | Take the graphic out |

## Build from source

The release packages are built and checked by the maintainer, then published on [Releases](https://github.com/YearNorth/quick-overlay/releases) with their checksums. The repository has no CI builds.

Everything builds from a Mac with the Command Line Tools (no Xcode): macOS against OBS 33.0.1 installed in `/Applications/OBS.app`, Windows as a cross build with clang-cl, lld and the Microsoft SDKs downloaded by xwin. Dependency hashes are pinned in the scripts.

```sh
python3 scripts/bootstrap-macos.py
cmake -S . -B build-release-mac -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0
cmake --build build-release-mac --parallel 6
ctest --test-dir build-release-mac
```

```sh
scripts/bootstrap-windows-cross.sh        # add "arm64" for Windows ARM64
cmake -S . -B build-release-win -DCMAKE_TOOLCHAIN_FILE=cmake/windows-clang-cl.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-release-win --parallel 6
scripts/check-windows-dll.sh build-release-win/quick-overlay.dll
```

`python3 scripts/package-release.py` builds the packages and `SHA256SUMS.txt` in `release/<version>`. How the code works: [docs/DEVELOPMENT_IT.md](docs/DEVELOPMENT_IT.md) (Italian).

## License

GPL-2.0-or-later, see [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). QuickOverlay is a YearNorth product, an independent project not affiliated with OBS Studio. OBS and related marks belong to their respective owners.
