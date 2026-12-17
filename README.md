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
- Builds 1.2/1.3 added motion transitions, Reduced Motion, the Tools menu,
  Quick Settings, the reworked Appearance/Workspace/System settings, touch
  drag/swipe, and new themes/profiles.
- **1.4.0** reworked performance and interaction based on a real-device log
  (HOS 23.5.0): 60 Hz frame cap, static-buffer slide/fade transition
  compositor, cached desktop scene, cache-first NRO discovery with a
  time-budgeted scan, cached homebrew icons, real heap usage via `mallinfo()`,
  full touch drag-and-drop with cross-desktop carry, redesigned top bar/dock,
  all six widget sizes, authentic Win98/SOCOMA/macOS theming, solid
  theme-scoped accents, gallery-screenshot wallpapers, and a five-item Tools
  menu.
- **1.4.1** fixed the issues reported from the 1.4.0 device log: deferred SD
  config saves (no more 100–300 ms write stalls during animations), desktop
  scene cache no longer invalidated by invisible memory fluctuations, icons
  decoded only while idle, cached library grid with instant scrolling, static
  top bar/dock during content slides, glitch-free Reduced Motion crossfades,
  bright Win98 game tiles, glossy PSP XMB chrome/wallpaper, SteamGridDB worker
  thread page-aligned (fixes `LibnxError_BadInput` 0x1759), gallery wallpapers
  accept PNG + `sdmc:/Nintendo/Album` + `sdmc:/switch/DeskNX/media` with scan
  diagnostics, and custom `.ttf` interface fonts from `DeskNX/fonts`.
- **1.5.0** adds two full-design themes — **Nintendo Switch HOME** (flat
  charcoal, square tiles with light frames, neon cyan selection, red/blue
  Joy-Con accents) and **PS Vita LiveArea** (bright gradient waves and bubbles,
  white translucent glass, very round cards, vivid blue selection) — plus
  Windows-style rounded title-bar plates with icon and window buttons for Win98
  widgets and game tiles, redesigned top-bar/dock buttons (circular icon discs,
  accent arrows, profile chevron, active sheen and glow), readable contrast on
  dark/light widgets and light overlay panels, per-card cached library sprites
  (scrolling no longer re-renders all cards), a larger SteamGridDB worker
  stack with failure logging, and host scenarios covering all eight themes.
  Switch build and CI are green; on-device verification on HOS 23.5 is still
  recommended.
- **1.5.1** audits every theme against real interface screenshots and fixes the
  PSP XMB theme: removed the invented glossy glass gradients/specular
  reflections from chrome (top bar, dock, widgets, overlays, settings/library
  panels now use flat dark translucent navy with thin blue rules), solid
  selection palette (no gradient accents) and a classic blue/cyan flowing XMB
  wave wallpaper. Other themes keep their documented adaptations.
- **1.6.0** continues the reference-fidelity pass from the audit:
  **Switch** now matches HOS HOME more closely (bare top bar without pills,
  circular bottom-row icons with a cyan active ring, and the selected game's
  title in neon cyan above the tile row on the flat Basic Black background);
  **PS Vita LiveArea** gets a bright blue sky-and-clouds wallpaper, frosted
  white cards with glossy circular pebble bubbles (cropped cover icon or
  colourful gradient glyph, specular arc and rim) in the library and on desktop
  covers, clean translucent white glass panels and a readable blue selected
  profile row; **macOS** gets a full-width frosted menu bar, bare menu-bar
  items, classic red/yellow/green traffic-light window controls on the settings
  sidebar and overlays, and stronger frosted panels that eliminate ghosting.
  Light-theme selected rows now use white text on the accent fill. Host
  scenarios (`review`, full suite, `dndspec`) and Switch build pass.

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
  Homebrew / Widgets / Favorites / Recent), sorting (name / recent / size),
  RU+EN search, manual rescan (ZR), and incremental result merging without
  wiping existing items, covers, favourites or layout. Recent lists items with
  a recorded launch and sorts newest first; Favorites shows starred items.
  Unavailable/broken items stay visible with an explanation; sizes come from
  the system/FS only and are hidden when unknown.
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
- **Motion & focus.** The main loop is capped at 60 Hz. Transitions render the
  target frame once and composite two pre-rendered buffers: during slides only
  the content area (tiles/wallpaper) slides while the top bar, profile chip,
  quick buttons and dock stay fixed in place; overlays, themes and wallpapers
  use a short crossfade (NEON blend on Switch, scalar fallback on host). The
  desktop scene and library grid are cached, so focus rings and edit guides
  draw as light overlays. Config writes are debounced to SD-idle frames and
  icons are decoded only while the UI is quiet. Focus is reachable with a
  controller across cards/widgets, the top bar (Up from the top row) and the
  dock (Down from the bottom row / last settings row). **Animations off** makes
  everything instant; **Reduced Motion** removes sliding, card morphs, focus
  scaling and scroll animation but keeps a short gentle crossfade on screen,
  desktop, theme and overlay changes. Decorative wallpaper glows/ribbons have
  their own toggle.
- **Themes.** Each theme restyles the whole interface, not just the wallpaper:
  - **SOCOMA** — Apple-inspired dark interface (iOS/macOS Dark Mode): frosted
    translucent surfaces, large continuous corners, `systemBlue` accent, solid
    Apple system accent colours, neutral labels and an abstract dark wallpaper
    with soft colour orbs.
  - **Windows 98** — square flat beveled gray chrome with solid navy selection
    (`#000080`), no gradients/shadows/glows on UI chrome and solid classic
    colour accents (Classic, Teal, Olive, Purple, Maroon, Gray). Widgets and
    game/homebrew tiles use rounded Windows-style blue title-bar plates with a
    window icon, bold white title and beveled minimize/maximize/close buttons.
    Authentic Windows-style wallpapers: **Fields** (Bliss-like rolling green
    hills with clouds and sun, the theme default), **Clouds** (classic cloudy
    sky) and **Classic** (solid `#008080` teal desktop).
  - **macOS** — full-width frosted menu bar with bare items, light frosted
    rounded panels and red/yellow/green window controls (traffic lights) on
    settings and overlays, Apple system accent colours and pastel wallpaper.
  - **PSP XMB** — flat dark translucent navy panels with thin blue rules and
    solid selection colours (no invented glass gloss on chrome, no gradient
    accents), dark flat widget cards and the classic blue/cyan flowing XMB
    wave wallpaper (gradient and glow live only in the wave itself).
  - **Switch (Nintendo Switch HOME-inspired)** — flat Basic Black charcoal
    background, nearly square game tiles and widgets with thin light frames,
    bare top bar without pills, circular bottom-row icons with a neon cyan
    active ring, selected game title in neon cyan above the tile row, and solid
    Joy-Con accents (Neon, Red, Blue, Green, Yellow, Purple).
  - **PS Vita (LiveArea-inspired)** — bright blue sky-and-clouds wallpaper,
    clean translucent white glass panels, frosted cards with glossy circular
    pebble bubbles (cover icon or colourful gradient glyph, specular arc and
    rim), dark readable text and solid Apple-style accent colours.
  - **Custom interface fonts** — drop `.ttf` files (for example free fonts
    from Google Fonts) into `sdmc:/switch/DeskNX/fonts` and pick one in
    Appearance → “Interface font”; Inter remains the built-in default and a
    missing/broken file falls back to Inter.
  - **Aurora, Sunset, Mint, Mono** — glass themes with gradient accent colours.
  Each theme has a matching procedural wallpaper and the accent picker adapts
  to the theme (solid Apple system colours for SOCOMA/macOS, classic solid
  colours for Win98, gradient accents for the glass themes).
- **Gallery wallpapers.** Appearance → “Wallpaper from gallery” opens a picker
  with two tabs (Built-in wallpapers / Gallery screenshots). Gallery scans
  `sdmc:/Nintendo/Album` and `sdmc:/switch/DeskNX/media` recursively
  (JPG/JPEG/PNG), newest first, logs per-root scan counts, decodes one
  thumbnail per frame (cached as raw RGBA under
  `sdmc:/switch/DeskNX/cache/wallpapers/`) and sets the chosen screenshot as
  the active desktop wallpaper (decoded at 960 px wide and cached in memory).
  Screenshots stored only in console internal memory are not reachable via
  `sdmc:`; copy them to one of the SD folders above. Wallpapers are stored per
  desktop; a missing file falls back to Aurora at startup. Works with
  controller (L/R switches tabs, D-pad selects, A applies) and touch.
- **Console profiles.** The top-bar profile chip shows the active console
  account (avatar when available, otherwise an initial) and opens the profile
  picker listing all accounts from `accountListAllUsers`. The chosen profile is
  saved in config and used for game launches where the system allows it:
  - In **Album applet mode** on HOS 11.0+, DeskNX sends SAMS
    `RequestToLaunchApplication` (`0x20`) with the selected account UID.
  - In **title-override (Application) mode**, DeskNX calls
    `appletRequestLaunchApplicationWithUserAndArgumentForDebug` with the
    chosen account UID (accepted with `rc=0` on HOS 23.5 in the 1.3.0 device
    log) and falls back to a normal launch under the current user if the
    system refuses it. The picker reports the selection as applied where the
    launch path supports it.
- **Top bar shortcuts.** The left pill is the profile chip (avatar/initial +
  name; opens the profile picker). The centre pill is the active desktop with
  previous/next arrows. Quick buttons on the right open the system Album
  (`albumLaShowAllAlbumFiles`), the controller/Joy-Con applet
  (`hidLaShowControllerSupport`) and DeskNX Settings (Appearance section),
  followed by the clock and battery/network readout. The old brand plate and
  the top “…” Tools button are gone. The top bar is controller-focusable:
  press Up from the top row, move with Left/Right, confirm with A, leave with
  Down or B. If an applet is refused in the current mode, a toast explains it.
- **Dock and Tools menu (L3 or dock “Tools”).** The bottom dock has four tabs:
  Desktop, Library, Desktops and Tools (Settings lives only in the top bar).
  Tools contains the five essential functions: Power (reboot, shutdown, exit;
  sleep is intentionally omitted because an NRO cannot hold it — use the
  Power button), Arrange / Edit, Add Widgets, Quick Settings (theme,
  wallpaper, animations, Reduced Motion, desktop manager, full Settings) and
  Runtime Diagnostics.
- **Quick Settings.** Theme, active desktop wallpaper, Animations, Reduced
  Motion, Desktop manager entry and a shortcut to full Settings; every change
  applies immediately with a toast/updated value. System Wi‑Fi/Bluetooth
  switches are not available to apps, so no fake toggles are shown — a note
  points to the console System Settings instead.
- **Settings.** Organised into Appearance (theme, theme-scoped accent,
  wallpaper, wallpaper-from-gallery picker, language, animations, Reduced
  Motion, wallpaper effects, 24-hour clock, small live previews and per-row
  descriptions), Workspace (desktop manager, rename/add/
  delete, wrap desktops, anchored context panels, bottom key hints, fixed 6×3
  grid explanation), System (console/firmware/memory/SD, SteamGridDB key,
  Diagnostics, component summary, reset all settings), Controls guide and
  About (reset appearance, Exit DeskNX). Lists longer than seven rows scroll
  smoothly and keep the focused row visible; the focused row’s description is
  shown in a footer with a preview swatch for appearance fields.
- **Runtime Diagnostics.** Live values only: renderer, measured FPS/frame time,
  library/scan counters, process memory, SD space, battery, network, controllers,
  firmware, launch/profile mode and appearance state; unknown values read
  “Unavailable”.
- **Persistence and reliability.** Config is written atomically with `.bak`
  rotation; a corrupt config falls back to `.bak`, then to defaults with a
  `.corrupt` copy of the damaged file. Invalid cards/desktops are dropped
  individually during validation. Layout, sizes, favourites, theme, motion
  and workspace preferences, filter/sort, profile and covers survive restarts;
  new fields default safely when absent. Launch failures open an explanatory
  modal instead of hanging or changing the layout.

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
| L3 (stick click) | Tools menu | Tools menu | Tools menu |

- **Focus route:** Up from a top-row desktop card (or the library toolbar /
  first settings row) moves focus to the top bar; Down from a bottom-row card
  (or the bottom of the library grid / last settings row) moves to the dock.
  Left/Right cycles top-bar controls or dock tabs, A activates, Up/Down or B
  returns to content. Focus rings animate in and remain high-contrast in every
  theme. Pressing Down on an empty desktop or empty library enters the dock.
- **Top bar (controller or touch):** gear → Settings, folder → system Album,
  gamepad → controller applet, “…” → Tools menu, desktop pill arrows →
  previous/next desktop, desktop pill → desktop manager, profile chip →
  profile picker. The brand pill returns to the desktop by touch.
- **Tools / Quick Settings / dialogs:** D-pad moves focus, A activates
  (toggles/choices apply immediately), B closes; tapping rows and left/right
  arrows works too. Power and Diagnostics close with B or A.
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
  In desktop edit mode a card can be dragged with a finger to a free cell and
  drops on release; in the library grid a vertical swipe scrolls/advances the
  selection without activating the card (short taps still activate). Menus and
  dialogs capture all input.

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
  source/config.cpp source/app.cpp source/app_nav.cpp source/motion.cpp \
  source/focus_nav.cpp source/tools_ui.cpp source/tools_render.cpp \
  source/render_common.cpp source/render_desktop.cpp \
  source/render_library.cpp source/render_settings.cpp \
  source/render_overlays.cpp source/sgdb_ui.cpp source/profiles_ui.cpp \
  source/stb_image_impl.cpp tools/host_platform.cpp tools/log_host.cpp \
  tools/preview_main.cpp -o hostbuild/desknx_host

./hostbuild/desknx_host romfs hostbuild/shots hostbuild/cfg \
  first rich edit launch library settings confirm dm themes profiles toolspec \
  touchspec honest corrupt
```

`tools/preview_main.cpp` drives scripted touches/button presses/gestures and
writes 122 BMP screenshots to `hostbuild/shots/`. Scenarios cover first run,
rich desktop, edit/move, launch states, library flows, settings/language/theme
changes, confirmation dialogs, desktop manager, all eight themes, top-bar
shortcuts, profile picker/selection and launch UID propagation, the
title-override profile notice, Tools/Quick Settings/Add Widgets/Power/
Diagnostics, Reduced Motion persistence, top-bar focus, desktop touch drag,
library swipe, Recent/Favorites filters, unavailable data and corrupt-config
recovery. `hostbuild/` is git-ignored.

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
  profile picker, top-bar applet shortcuts, new themes and SteamGridDB UI, as
  well as the 1.3 motion layer, Tools menu, Quick Settings, settings rewrite
  and touch gestures are exercised on the host harness and cross-compiled for
  Switch, but should be smoke-tested on the console (especially crossfade
  timing and 60 fps responsiveness on real hardware).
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
- System Wi‑Fi/Bluetooth/power toggles are not controllable by this NRO, so
  Quick Settings does not pretend to switch them; the Power menu only exposes
  reboot, shutdown and exit, and notes that sleep requires the Power button.
- The desktop grid is fixed at 6×3 (settings explain this rather than exposing
  a non-functional grid-size control).
- The application icon is embedded; there is no custom animated boot logo.
