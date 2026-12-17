# DeskNX

A homebrew desktop and launcher for Nintendo Switch, built as a real `.nro`
with devkitPro (devkitA64 + libnx) and C++20.

DeskNX boots straight to a desktop, prepares a first-run layout, and lets you
organise installed games, Homebrew NROs and live system widgets on up to 12
desktops. The UI is a custom software renderer at 1280×720 with a bundled
Inter font, procedural wallpapers, RU/EN localisation, keyboard and touch
controls, atomic config persistence, and honest error/unavailable states.

## Status

- Application code, Switch platform backend and CI build are implemented.
- Builds cleanly with devkitPro locally and in GitHub Actions; the workflow
  uploads `desknx-nro` (`desknx.nro` + `desknx.nacp`).
- UI flows, persistence, config recovery, launching logic and failure states
  are covered by the host preview harness with simulated platform data.
- **Not yet verified on physical Switch hardware.** Game launching from applet
  mode and Homebrew chain-loading depend on the console's system loaders (see
  [Running on a Switch](#running-on-a-switch)); please report what works on
  your console.

## Features

- **Desktop.** 6×3 cell grid, up to 12 desktops, per-desktop name and
  wallpaper, last active desktop restored, first-run setup creates starter
  widgets automatically. Free cells are invisible until edit mode.
- **Cards.** Games, Homebrew and widgets are distinct object types. Six sizes
  (`1×1`, `2×1`, `3×1`, `2×2`, `3×2`, `2×3`) with size-adaptive composition,
  rounded cover-first tiles, gradient legibility, selection highlight, and
  themed fallback covers. Per-card menu: launch/open, favourite, move to
  desktop, size, rename, cover style, details, and **remove tile** (does not
  uninstall games or delete files).
- **Library.** Adaptive card grid with detail pane, filters (All / Games /
  Homebrew / Widgets), sorting (name / recent / size), RU+EN search, manual
  rescan (ZR), and gradual result merging without wiping existing items,
  covers, favourites or layout. Unavailable/broken items stay visible with an
  explanation; sizes come from the system/FS only and are hidden when unknown.
- **Widgets.** Clock, Battery, Memory, Storage, Network and Controllers.
  Clocks refresh every second; system sensors every 4 seconds; readings are
  shown as “Unavailable” rather than fabricated when a service is missing.
- **Settings.** Themes (Aurora, Sunset, Mint, Mono), accent colour, desktop
  wallpaper, interface language (Русский/English), animations, 24-hour clock,
  desktop manager, console/system information, full control guide, and an
  About section with appearance reset and Exit DeskNX.
- **Persistence and reliability.** Config is written atomically with `.bak`
  rotation; a corrupt config falls back to `.bak`, then to defaults with a
  `.corrupt` copy of the damaged file. Invalid cards/desktops are dropped
  individually during validation. Launch failures open an explanatory modal
  instead of hanging or changing the layout.

See [`docs/SPEC.md`](docs/SPEC.md) for the detailed product specification
(sections 8–17, in Russian).

## Controls

| Input | Desktop | Library | Settings |
| --- | --- | --- | --- |
| D-pad / left stick | card focus | grid cursor; Up from the first row focuses the toolbar | rows (Up/Down) / values (Left/Right) |
| A | launch game/Homebrew; widget → size menu; empty desktop → library | launch/action; on toolbar — search / sort / refresh | activate selected item |
| B | — | grid → desktop; toolbar or detail actions → grid | back to previous screen |
| X | card context menu | item menu | — |
| Y | toggle favourite | toggle favourite | — |
| L / R | previous / next desktop | previous / next filter | previous / next section |
| ZL | enter edit mode | — | — |
| ZR | — | rescan library | — |
| + | card details (without focus → library) | item details | — |
| − | settings | settings | — |

- **Edit mode:** D-pad moves the cursor or the held card; A picks up / drops a
  card (only free positions are valid); X opens the size menu for the card
  under the cursor or held; Y toggles favourite; B cancels a held card, then
  exits edit mode; ZL exits edit mode.
- **Menus:** D-pad selects, A confirms, B closes; tapping outside closes the
  menu. **Confirmation dialogs:** Left/Right switches focus, A confirms, B
  cancels; buttons are tappable. Error and details dialogs close with A, B, X
  or a tap.
- **Desktop manager** (tap the desktop pill in the top bar or open it from
  Settings): D-pad moves tile focus, A opens a desktop or activates the “+”
  tile, X deletes (with confirmation), Y renames, + adds a desktop, L/R
  switches the active desktop, B closes. Focused tiles also expose touch
  Rename/Delete buttons.
- **Touch** works across cards, docks, toolbar, menus, settings rows, desktop
  manager tiles and dialog buttons. Menus and dialogs capture all input.

## Build

### GitHub Actions (recommended)

Every push to `main` builds `desknx.nro` in the `devkitpro/devkita64:latest`
container and uploads `desknx.nro` + `desknx.nacp` as the `desknx-nro`
artifact (`Build NRO` workflow). Download it with:

```sh
gh run download -n desknx-nro
```

### Locally with devkitPro

Requirements: [devkitPro](https://devkitpro.org/wiki/Getting_Started) with
`switch-dev` (devkitA64, libnx, switch-tools) and `DEVKITPRO` pointing to the
installation.

```sh
make -j"$(nproc)"
```

The build produces `desknx.nro` in the project root. `NROFLAGS` in the
Makefile embeds `desknx.nacp`, the RomFS fonts (`romfs/`) and the application
icon (`assets/icon.jpg`); without these flags `elf2nro` would emit a bare
executable without fonts or metadata.

> On Windows + MSYS2, GNU make dislikes spaces in the project path. If the
> checkout path contains spaces, map a drive letter first
> (`subst X: "C:\path\to\SWIDESKNX"`) and build from `X:\`, or use CI. With the
> devkitPro MSYS2 shell also export `DEVKITPRO=/c/devkitPro`,
> `DEVKITARM=$DEVKITPRO/devkitA64`, and add
> `$DEVKITPRO/tools/bin:$DEVKITARM/bin` to `PATH`.

## Running on a Switch

1. Copy `desknx.nro` to `sdmc:/switch/desknx.nro` on the SD card and launch it
   from hbmenu, or send it over the network (hbmenu netloader):
   `nxlink -s -a <switch-ip> desknx.nro`.
2. Start DeskNX from hbmenu as usual, or **hold R while launching an installed
   game** to open hbmenu and start DeskNX as a title-override application.
   - **Application (title override) mode:** launching a game uses
     `appletRequestLaunchApplication`; DeskNX saves state and exits so the
     system starts the title.
   - **Applet mode (Album):** DeskNX sends a launch request (`SAMS`, message
     100) to the system HOME applet with the title ID and last user, then
     exits. Whether the console accepts this depends on the firmware/loader; if
     it fails, DeskNX shows the error and you can launch the game from the
     console menu or switch to title override.
   - **Homebrew:** DeskNX validates the path (must exist under
     `sdmc:/switch`), calls `envSetNextLoad` and exits; hbmenu/Atmosphere then
     chain-loads the chosen NRO. If the loader reports no next-load support, a
     clear message is shown. Widgets are never “launched”.
3. Exit DeskNX from **Settings → About → Exit DeskNX** (config is saved first).

Runtime paths and notes:

- Config: `sdmc:/switch/DeskNX/config.json` (backup `config.json.bak`;
  quarantined damaged file `config.json.corrupt`).
- Log: `sdmc:/switch/DeskNX/desknx.log` (startup stages, libnx service
  results, config/font/scan/launch events, first-frame render stages and
  fatal-signal markers; every line is flushed immediately and also mirrored to
  stdout, so `nxlink -s` shows the same output live). Failed assertions and
  library diagnostics written to stderr are captured in the same file. At
  512 KB the previous log is kept as `sdmc:/switch/DeskNX/desknx-prev.log`.
- If DeskNX closes because of an error, copy `desknx.log` from the SD card
  together with the Atmosphère crash report (`sdmc:/atmosphere/crash_reports/`
  or `fatal_errors/`). If the log has no new `log start` line, the failure
  happened before DeskNX's `main()` (loader/RomFS/title setup) and the crash
  report or error text is the main clue.
- Homebrew discovery scans `sdmc:/switch` recursively (up to 4 levels) for
  `.nro` files, skipping DeskNX itself. Files outside `sdmc:/switch` are
  never launched or modified.
- DeskNX makes no network requests and collects no telemetry. `nxlink` is only
  used for transferring the NRO/logs. Only DeskNX's own temp/backup/log files
  are written on the SD card.

## Host preview harness (development only)

The PC build runs the real `App` with a simulated `HostPlatform` and bundled
fixtures. It is for UI/logic iteration and never touches Switch services; all
library and system data in screenshots are synthetic.

```sh
mkdir -p hostbuild
g++ -std=gnu++20 -O2 -fno-rtti -fno-exceptions -Wall -Wextra -Ivendor \
  source/gfx.cpp source/text.cpp source/icons.cpp source/theme.cpp \
  source/config.cpp source/app.cpp source/app_nav.cpp \
  source/render_common.cpp source/render_desktop.cpp \
  source/render_library.cpp source/render_settings.cpp \
  source/render_overlays.cpp source/stb_image_impl.cpp \
  tools/host_platform.cpp tools/preview_main.cpp \
  -o hostbuild/desknx_host

./hostbuild/desknx_host romfs hostbuild/shots hostbuild/cfg \
  first rich edit launch library settings confirm dm themes honest corrupt
```

`tools/preview_main.cpp` drives scripted touches/button presses and writes
BMP screenshots to `hostbuild/shots/`. Scenarios cover first run, rich
desktop, edit/move, launch states, library flows, settings/language/theme
changes, confirmation dialogs, desktop manager, themes, unavailable data and
corrupt-config recovery. `hostbuild/` is git-ignored.

## Project layout

- `source/` — application, rendering, config/model and platform sources
  (`main.cpp`, `platform_switch.cpp`, `app*.cpp`, `render_*.cpp`, etc.)
- `romfs/fonts/` — bundled Inter font files and licence
- `assets/icon.jpg` — application icon embedded in the NRO
- `tools/` — host preview harness and simulated platform
- `vendor/` — `stb_image.h`, `stb_truetype.h`, `nlohmann/json.hpp`
- `docs/SPEC.md` — product/logic specification (RU)
- `.github/workflows/build.yml` — CI build and artifact upload
- `Makefile` — devkitPro/libnx build

## Credits and third-party notices

- **Inspiration:** DeskNX's product direction and some UI/API ideas are
  informed by [CardsNX](https://github.com/ad3333m/CardsNX) (GPL-3.0). No
  CardsNX source code is copied or included in this repository; DeskNX is an
  original C++20 implementation.
- **Inter** font (Rasmus Andersson) — SIL Open Font License 1.1; see
  `romfs/fonts/Inter-LICENSE.txt`.
- **stb_image / stb_truetype** (Sean Barrett et al.) — public domain / MIT;
  licence text is in the respective headers under `vendor/`.
- **nlohmann/json** (Niels Lohmann) — MIT; licence text is in `vendor/json.hpp`.
- **NroScanner** (`include/desknx/NroScanner.hpp`) — adapted from
  [Transwitch](https://github.com/moroskinbiba-crypto/Transwitch) (MIT).
- **SteamGridDB client** (`include/desknx/SteamGridDbClient.hpp`,
  `source/steamgriddb_client.cpp`) — adapted from Transwitch (MIT); cover
  artwork is fetched from SteamGridDB using the user's own API key.

## Known limitations

- Physical Switch testing has not been performed in this environment. The NRO
  is cross-compiled, layout-verified (RomFS/NACP/icon sections) and exercised
  on the host harness only.
- In applet mode, game launching depends on the system HOME accepting the SAMS
  request; title-override/application mode is the reliable path. Homebrew
  chain-loading requires a loader that implements next-load (hbmenu).
- The library scan snapshot (title list/NACP/icon metadata and NRO header
  reads) is collected synchronously before staged merging, so the first scan
  with a large library can pause briefly. Icons are decoded lazily afterwards.
- Cover art is not downloaded: cards use installed title icons / NRO icons when
  available, otherwise procedural accent covers (auto / accent / dark / light).
- The application icon is embedded; there is no custom animated boot logo.
