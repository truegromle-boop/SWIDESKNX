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
- Builds with devkitPro locally and in GitHub Actions; the workflow uploads
  `desknx-nro` (`desknx.nro` + `desknx.nacp`).
- The core desktop, widgets, incremental library scan, cover cache and
  performance fixes from 1.1.0 were verified on a physical Switch (HOS 23.5.0,
  Atmosphère).
- UI flows, persistence, config recovery, launching logic, profiles, themes
  and failure states are covered by the host preview harness with simulated
  platform data.
- On-device smoke testing of the 1.2 additions (profile picker, top-bar
  applet shortcuts, four new themes, SteamGridDB cover download) is still
  pending; the console-specific limits of profile switching are described
  below.

## Features

- **Desktop.** 6×3 cell grid, up to 12 desktops, per-desktop name and
  wallpaper, last active desktop restored, first-run setup creates starter
  widgets automatically. Free cells are invisible until edit mode.
- **Cards.** Games, Homebrew and widgets are distinct object types. Six sizes
  (`1×1`, `2×1`, `3×1`, `2×2`, `3×2`, `2×3`) with size-adaptive composition,
  rounded cover-first tiles, gradient legibility, selection highlight, and
  themed fallback covers. Per-card menu: launch/open, favourite, move to
  desktop, size, rename, cover style, **SteamGridDB cover…**, details, and
  **remove tile** (does not uninstall games or delete files).
- **Library.** Adaptive card grid with detail pane, filters (All / Games /
  Homebrew / Widgets), sorting (name / recent / size), RU+EN search, manual
  rescan (ZR), and incremental result merging without wiping existing items,
  covers, favourites or layout. Unavailable/broken items stay visible with an
  explanation; sizes come from the system/FS only and are hidden when unknown.
- **Covers via SteamGridDB.** Add your own SteamGridDB API key in
  **Settings → System → SteamGridDB API key…**, then open the item menu and
  choose **Обложка SteamGridDB…** / **SteamGridDB cover…**. Pick the matching
  game, browse Grid or Hero artwork, apply it, or reset to the installed icon.
  Cover files are cached on SD (`sdmc:/switch/DeskNX/covers/<titleid>.img`) and
  keep working offline after download. Without a key or network the picker
  says so instead of inventing artwork.
- **Widgets.** Clock (analogue, digital, and month calendar in large sizes),
  Battery (console % plus Joy-Con L/R charge and charging state), Memory,
  Storage, Network (connection type, IP, Wi-Fi signal) and Controllers
  (per-controller battery). Readings are shown as “Unavailable” rather than
  fabricated when a service is missing.
- **Themes.** Aurora, Sunset, Mint, Mono, **SOCOMA** (flat technical panels,
  grid wallpaper, cyan accents), **Windows 98** (classic teal desktop, flat
  beveled gray chrome, navy title accents), **macOS** (light frosted rounded
  panels and pastel wallpaper), and **PSP XMB** (dark blue wave/cross-media
  inspired look). Each theme has a matching procedural wallpaper; accent
  colours and per-desktop wallpapers remain selectable.
- **Console profiles.** The top-bar profile chip shows the active console
  account (avatar when available, otherwise an initial) and opens the profile
  picker listing all accounts from `accountListAllUsers`. The chosen profile is
  saved in config and used for game launches where the system allows it:
  - In **Album applet mode** on HOS 11.0+, DeskNX sends SAMS
    `RequestToLaunchApplication` (`0x20`) with the selected account UID.
  - In **title-override (Application) mode**, retail HOS ignores launcher
    account overrides; DeskNX tries the debug user-launch API and otherwise
    falls back to a normal launch under the current user. The picker shows an
    explicit notice in this mode so the selection is not misrepresented as
    applied.
- **Top bar shortcuts.** Gear opens DeskNX Settings (System section), folder
  opens the system Album (`albumLaShowAllAlbumFiles`), gamepad opens the
  system controller/Joy-Con applet (`hidLaShowControllerSupport`). If an
  applet is refused in the current mode, a toast explains it.
- **Settings.** Themes, accent colour, desktop wallpaper, interface language
  (Русский/English), animations, 24-hour clock, desktop manager,
  console/system information, SteamGridDB API key, full control guide, and an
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

- **Top bar (touch or tap):** brand pill → desktop, gear → Settings,
  folder → system Album, gamepad → controller applet, desktop pill arrows →
  previous/next desktop, profile chip → profile picker.
- **Profile picker:** Up/Down selects an account, A applies it, B closes;
  tapping a row selects it, tapping outside closes. In title-override mode a
  note explains that the console will still launch games under the current
  user.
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
- **Touch** works across cards, docks, toolbar, top-bar shortcuts, profile
  picker, menus, settings rows, desktop manager tiles and dialog buttons.
  Menus and dialogs capture all input.

## Build

### GitHub Actions (recommended)

Every push to `main` builds `desknx.nro` in the `devkitpro/devkita64:latest`
container and uploads `desknx.nro` + `desknx.nacp` as the `desknx-nro`
artifact (`Build NRO` workflow). Download it with:

```sh
gh run download -n desknx-nro
```

The workflow installs `switch-curl` from devkitPro pacman for SteamGridDB
artwork requests.

### Locally with devkitPro

Requirements: [devkitPro](https://devkitpro.org/wiki/Getting_Started) with
`switch-dev` (devkitA64, libnx, switch-tools), `switch-curl` and `switch-zlib`,
and `DEVKITPRO` pointing to the installation.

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
     system starts the title. The selected profile cannot override the
     account on retail HOS in this mode.
   - **Applet mode (Album):** on HOS 11.0+ DeskNX sends SAMS
     `RequestToLaunchApplication` (`0x20`) with the title ID and the selected
     console profile UID, then exits. If the console rejects the request,
     DeskNX shows the error and you can launch the game from the console menu
     or switch to title override.
   - **Homebrew:** DeskNX validates the path (must exist under
     `sdmc:/switch`), calls `envSetNextLoad` and exits; hbmenu/Atmosphere then
     chain-loads the chosen NRO. If the loader reports no next-load support, a
     clear message is shown. Widgets are never “launched”.
3. Exit DeskNX from **Settings → About → Exit DeskNX** (config is saved first).

Runtime paths and notes:

- Config: `sdmc:/switch/DeskNX/config.json` (backup `config.json.bak`;
  quarantined damaged file `config.json.corrupt`).
- Log: `sdmc:/switch/DeskNX/desknx.log` (startup stages, libnx service
  results, config/font/scan/launch/profile events, applet calls, first-frame
  render stages and fatal-signal markers; every line is flushed immediately and
  also mirrored to stdout, so `nxlink -s` shows the same output live). At
  512 KB the previous log is kept as `sdmc:/switch/DeskNX/desknx-prev.log`.
- Metadata/icon caches: `sdmc:/switch/DeskNX/cache/`.
- Downloaded SteamGridDB covers: `sdmc:/switch/DeskNX/covers/<titleid>.img`
  (`Grid/Hero` artwork selected by the user; reset removes the override).
- If DeskNX closes because of an error, copy `desknx.log` from the SD card
  together with the Atmosphère crash report (`sdmc:/atmosphere/crash_reports/`
  or `fatal_errors/`). If the log has no new `log start` line, the failure
  happened before DeskNX's `main()` (loader/RomFS/title setup) and the crash
  report or error text is the main clue.
- Homebrew discovery scans `sdmc:/switch` recursively (up to 4 levels) for
  `.nro` files, skipping DeskNX itself. Files outside `sdmc:/switch` are
  never launched or modified.
- DeskNX itself makes network requests only when you download SteamGridDB
  artwork with your own API key (system applets opened from the top bar may
  use network independently). DeskNX has no telemetry.

## Host preview harness (development only)

The PC build runs the real `App` with a simulated `HostPlatform` and bundled
fixtures. It is for UI/logic iteration and never touches Switch services; all
library and system data in screenshots are synthetic.

```sh
mkdir -p hostbuild
g++ -std=gnu++20 -O2 -fno-rtti -fno-exceptions -Wall -Wextra -Ivendor -Iinclude \
  source/gfx.cpp source/text.cpp source/icons.cpp source/theme.cpp \
  source/config.cpp source/app.cpp source/app_nav.cpp \
  source/render_common.cpp source/render_desktop.cpp \
  source/render_library.cpp source/render_settings.cpp \
  source/render_overlays.cpp source/sgdb_ui.cpp source/profiles_ui.cpp \
  source/stb_image_impl.cpp tools/host_platform.cpp tools/log_host.cpp \
  tools/preview_main.cpp -o hostbuild/desknx_host

./hostbuild/desknx_host romfs hostbuild/shots hostbuild/cfg \
  first rich edit launch library settings confirm dm themes profiles honest corrupt
```

`tools/preview_main.cpp` drives scripted touches/button presses and writes 103
BMP screenshots to `hostbuild/shots/`. Scenarios cover first run, rich
desktop, edit/move, launch states, library flows, settings/language/theme
changes, confirmation dialogs, desktop manager, all eight themes, top-bar
shortcuts, profile picker/selection and launch UID propagation, the
title-override profile notice, unavailable data and corrupt-config recovery.
`hostbuild/` is git-ignored.

## Project layout

- `source/` — application, rendering, config/model and platform sources
  (`main.cpp`, `platform_switch.cpp`, `app*.cpp`, `render_*.cpp`,
  `profiles_ui.cpp`, `sgdb_ui.cpp`, `steamgriddb_client.cpp`, etc.)
- `source/theme.*` — themes, wallpapers, palettes and chrome style flags
- `include/desknx/` — adapted Transwitch helpers (`NroScanner.hpp`,
  `SteamGridDbClient.hpp`)
- `romfs/fonts/` — bundled Inter font files and licence
- `assets/icon.jpg` — application icon embedded in the NRO
- `tools/` — host preview harness and simulated platform
- `vendor/` — `stb_image.h`, `stb_truetype.h`, `nlohmann/json.hpp`
- `docs/SPEC.md` — product/logic specification (RU)
- `docs/PLAN.md` — development roadmap and verification notes (RU)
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

- On-device verification covers the 1.1.0 desktop/widgets/scan build; the 1.2
  profile picker, top-bar applet shortcuts, new themes and SteamGridDB UI are
  exercised on the host harness and cross-compiled for Switch, but should be
  smoke-tested on the console.
- In title-override (Application) mode retail HOS does not let a launcher
  choose the account; profile selection only takes effect in Album applet mode
  (HOS 11.0+, SAMS `0x20`) or on environments that accept the debug
  user-launch API. Homebrew chain-loading requires a loader that implements
  next-load (hbmenu).
- Picking the system Album or controller applet is delegated to Nintendo's
  applets; if the current applet mode/state does not allow opening them, DeskNX
  reports that instead of pretending they opened.
- SteamGridDB artwork requires a user-supplied API key and network access;
  DeskNX does not scrape metadata or download covers automatically.
- The library scan is incremental and cached, but the very first scan of a
  large library still walks titles/NROs in small steps and can take a while.
- Cover styles remain procedural when no installed icon/SGDB cover is
  available (auto / accent / dark / light).
- The application icon is embedded; there is no custom animated boot logo.
