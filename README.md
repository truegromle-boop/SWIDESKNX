# DeskNX

A homebrew desktop and launcher for Nintendo Switch, built as a real `.nro`
with devkitPro (devkitA64 + libnx) and C++20.

DeskNX boots straight to a desktop, prepares a first-run layout, and lets you
organise installed games, Homebrew NROs and live system widgets on up to 12
desktops. The UI is a custom software renderer at 1280×720 with a bundled
Inter font, procedural wallpapers, RU/EN localisation, keyboard and touch
controls, atomic config persistence, and honest error/unavailable states.

## Status

- **1.8.11: HOME Album prompt and desktop paging.** From the top bar or
  Switch functions, hold R in the prompt, press A and keep R held until
  Album opens. The default Atmosphère PhotoViewer binding is `!R` for HBL;
  with custom bindings, select Open manually and use the appropriate button.
  This is a workaround to test, not a confirmed fix. No changes to Atmosphère
  settings, the 8 s handoff guard or direct NRO launch. With sufficient heap,
  HOME keeps two previous card layers and two backgrounds for repeat visits.
  After 15 s of inactivity only decorative glow ticks slow down.

- **1.8.10: Album launch and stall diagnostics.** The HOME host now uses
  PhotoViewer's HOME argument and refuses to launch over an ExeFS replacement.
  Each launchable-event wait for Album is limited to 500 ms. If handoff is
  still unconfirmed after 8 seconds and AM confirms DeskNX has focus, request
  a graceful exit once. No forced timeout for browsing. NRO launch is unchanged.
  Startup saves up to 64 KiB of previous complete log lines in `desknx-last.log`.
  The reported slowdown still needs console verification (TESTING.md, step 14).

- Application code, Switch platform backend and CI build are implemented.
- Builds with devkitPro locally and in GitHub Actions; CI runs the host test
  suite (scenarios + self-test), an ASan/UBSan host job, and the NRO build, and
  uploads `desknx-nro` (`desknx.nro` + `desknx.nacp`) plus review screenshots.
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
- **1.7.0** is the stability + UX overhaul from the audit:
  - **CI is a real gate now:** host scenarios run in CI with self-test checks
    (config v2 migration/limits, SteamGridDB JSON fixtures, palette contrast,
    layout invariants, cache manager, boot guard), plus an ASan/UBSan job and
    the NRO build. Build ID (git SHA) is logged and shown in About/Diagnostics.
  - **Backend hardening:** SteamGridDB worker rewritten around immutable job
    state moved into the worker thread (no `this` access), cooperative
    cancellation wired to libcurl, superseding requests instead of “busy”
    errors, deterministic join on shutdown/supersede, unique preview temp files,
    one retry for transient network/5xx errors, structured stage/duration logs,
    and a JSON parser built on vendored `nlohmann::json` with Unicode-surrogate
    and malformed-response tests. Image dimensions are checked before decoding
    (downloaded art, album shots, icons) with strict pixel/size caps.
  - **Data safety & caches:** config schema v2 with in-place migration, boot
    guard/safe mode (repeated unfinished starts quarantine `config.json.crash`
    and load defaults), stale `.tmp` cleanup on startup, atomic icon cache
    writes, cache inventory + clear-cache action (keeps user-applied covers) and
    a diagnostics report saved to `DeskNX/diagnostics.txt`.
  - **Compact, original UI:** slim top bar with passive clock/status (no fake
    button pills), compact dock, neutral theme-aware keycaps instead of colored
    console chips, TV-friendly UI scale setting, first-run onboarding (language,
    theme, scale) and a game-first home screen (up to 6 games/homebrew, widgets
    opt-in). Library is now a full-width 4-column grid with 12 cards visible,
    single-row compact toolbar, and a collapsible opaque details drawer opened
    from the toolbar, with touch and controller paths. Settings uses a compact
    sidebar/list layout with 10 visible rows and no permanent description box;
    Tools is a compact command panel without redundant “Available” badges;
    Profiles uses content-sized panels; macOS library cards are frosted light;
    glass overlays are opaque (no ghost text); first-run PSP rename to
    **PSP Wave** keeps the flat blue wave style without overclaiming XMB.
- **1.7.1** fixes the PS Vita cover treatment and a few polish issues found
  while reviewing the screenshots:
  - **PS Vita artwork is now full-bleed** — icons and fallback covers fill the
    whole card/tile instead of sitting as a small circular “pebble” bubble
    inside a mostly empty frosted card. Fallback covers use the full tile with
    diagonal LiveArea-style ribbons and a large glyph (no circular motifs);
    Light/Dark/Accent cover styles restyle the same full-tile artwork. The
    title sits on a stronger bottom scrim for TV readability, tile corner radii
    are derived consistently from the theme corner scale (artwork, scrim,
    shadow, selection ring), and the type chip switches to a dark glass pill on
    light-style covers. Host fixture covers are now abstract squares/bars rather
    than circles, so review screenshots no longer mislead.
  - **Small contrast/state fixes:** pending spinners on dark status pills use a
    light colour on all themes (previously dark-on-dark on light themes), and
    non-auto cover styles in the PS Vita library keep their type/colour
    distinction.
- **1.7.2** is a usability/network polish pass from console feedback:
  - **Selection highlight:** the thick hard focus outline was replaced by a soft
    accent→accent2 glow on desktop cards, widgets, library cards and the top-bar
    lane (Win98 keeps a thin crisp classic outline). Fixed a focus-animation bug
    where `focusPhase()` could stay at 0 after navigating Settings/overlays, so
    the selected card's highlight could disappear after closing menus.
  - **Touch tiles:** moving a tile now requires holding a finger for ~2 seconds;
    short swipes are ignored (neither picked up nor launched) instead of
    entering drag mode after 0.32 s or an 18 px move.
  - **Widgets:** the Clock widget shows a month calendar on the right starting
    at 2×1, with stretched month rows and an analogue clock on larger sizes
    (2×2, 3×2, 2×3) to fill wasted space; Memory 2×2 adds a process-limit row;
    Controllers no longer lists Joy-Con L/R twice (Joy-Con entries are filtered
    from the generic battery list, leaving one Joy-Con charge section). PS
    Vita/macOS top-bar controls and read-outs are vertically centred on the
    strip.
  - **Live wallpaper (formerly “Wallpaper effects”):** the toggle now clearly
    changes the wallpaper (glows, waves and diagonal light ribbons on vs a plain
    static gradient/background off) and enables a subtle gyroscope tilt parallax
    of the background. Parallax is disabled with Reduced Motion or Animations
    off; cards stay static via a transparent desktop-cards cache and an
    overscanned background cache. If the console exposes no six-axis sensor, the
    background simply stays static.
  - **SteamGridDB:** the console log showed search succeeded but the artwork
    request timed out twice (2×15 s). Requests now force HTTP/1.1 and identity
    encoding, use a fresh connection on retry, add explicit
    `limit=50&page=0` + PNG/JPEG mime filters, and log
    `sgdb: http begin/ok/fail` with attempt/status/bytes. An assets failure
    returns to the match list with an inline error and A = Retry instead of
    restarting the search.
  - **Tests:** the new `parallax` scenario asserts gyro tilt shifts the
    background while cached cards stay pixel-identical, and
    `dnd.short_swipe_ignored` asserts a quick swipe neither launches nor moves
    a tile. Console verification of a full SteamGridDB cover apply and real
    six-axis motion is still required.
- **1.7.3** follows the 1.7.2 console log and feedback:
  - **Why glow/parallax were invisible in 1.7.2:** the log showed the console
    was on the **Windows 98** theme with **Reduced Motion** enabled. Win98 used
    the thin classic outline instead of the glow, and Reduced Motion disabled
    parallax. Now the soft accent glow is drawn on **all themes including
    Win98** (as a focus-state overlay over flat chrome), and parallax remains
    available in Reduced Motion with a gentler 0.72× amplitude and slower
    smoothing (still off when Animations are off or Live wallpaper is off).
    The same log confirmed `sixaxis handheld ok` / `fullkey ok` and a fully
    working SteamGridDB flow (search, 17–28 assets in ~0.4 s, previews, cover
    applied).
  - **Bluetooth in the Network widget:** every size now shows the Bluetooth
    adapter state (`setsysGetBluetoothEnableFlag`: enabled/disabled/Unavailable)
    and the count of controllers linked over Bluetooth
    (`hidGetNpadInterfaceType`), alongside Wi-Fi/IP/connection state. Compact
    1×1 combines them as `BT: вкл · 1`; larger sizes show explicit rows/blocks.
  - **Plan progress — cache quotas:** added a pure eviction policy
    (`source/cache_policy.h`, oldest mtime first, name tie-break, owned by host
    tests) used by the Switch backend at startup to trim cached icons to
    24 MiB and wallpaper thumbnails to 16 MiB; transient `_preview_*`
    SteamGridDB previews in `covers/` are removed at startup. User-applied
    covers are never touched by this policy. Self-test covers oldest-first,
    under-quota, tie-break and zero-quota eviction.
- **1.7.4** responds to the next console feedback passed on from 1.7.3:
  - **Parallax is noticeably stronger:** normalized tilt gain raised to
    ×4.0/×3.2 with a smaller deadzone and a base range of **±26 / ±16 px**
    (was ±14/±8 px; background overscan increased to 36 px). Under Reduced
    Motion it uses 0.85× amplitude (~±22/±13 px) and slower smoothing; it is
    still disabled only when Animations are off or Live wallpaper is off.
  - **Top bar icons are larger:** quick buttons 23.5 px (22 px on bare bars),
    profile avatar 34 px (initial 15.5 px), desktop chevrons 20 px, library/
    settings section icon 22 px, Wi-Fi 24 px, battery glyph 1.2× with the
    battery percentage at 14.2 px and adjusted spacing.
  - **The selection glow now actually flows:** a bright sheen arc travels
    around the tile contour while accent↔accent2 alternate around the edge
    (refreshed at ~20 fps, ~12 fps in Reduced Motion, frozen with Animations
    off). Works on every theme including Win98.
  - **Delete from console in the library context menu:** games get a
    destructive **«Удалить с консоли…» / “Delete from console…”** action with a
    confirmation dialog (Cancel focused by default). Games are removed via
    `nsDeleteApplicationCompletely`; homebrew `.nro` files are deleted from the
    SD card (only valid `sdmc:/switch/*.nro` paths). DeskNX removes the item’s
    config state and cards from all desktops and best-effort clears its game
    cache/icon/custom cover; failures show the console error code.
  - **Tests:** new `deletespec` verifies game uninstall and homebrew file
    deletion (including desktop card removal) and `parallax` now also checks
    that normal and Reduced Motion glows change pixels over time.
- **1.8.9** is a GitHub updater speed and diagnostics release prompted by the
  1.8.8 console report that downloading the ~5 MB update took too long:
  - **Update worker moved off the UI core:** on Switch `threadCreate(...,
    prio, -2)` binds a thread to the process default core (core 0), the same
    core as the 60 Hz main UI thread at higher priority `0x2C`. While the
    Update overlay is busy it redraws every frame (the old 1.8.5 console log
    showed 25 ms frames / 40 FPS and 3.7 s stalls between a 10 KB HTTP response
    and its parse), so the lower-priority `0x30` worker only ran in blocking
    gaps during metadata checks, TLS/IPC reads and SD writes. 1.8.9 starts
    the update worker on core 1 (`update: worker core=1 prio=0x30`; hbloader
    allows cores 0-2 in applet and application modes). If core 1 is denied by
    a restricted core mask, it falls back to the default core at the normal
    `0x30` priority; transfer callbacks boost the worker to `0x2A` right before
    each network `curl_easy_perform` (release check and fresh metadata fetch,
    retries, NRO and NSP downloads) and restore `0x30` immediately afterwards,
    before metrics/fflush/fsync/fclose/SHA-256/validation and install
    (`updateNetworkBeginCallback` / `updateNetworkDoneCallback`). The
    boost/restore priorities are written
    before `threadStart`, so the worker only reads them, and the log shows
    `update: worker core=default prio=0x30 network_boost=0x2A ...` plus
    `update: worker prio boosted=.../restored=...` pairs.
  - **No duplicate release check:** pressing Install reuses the `ReleaseInfo`
    cached by the preceding check instead of querying `api.github.com` again
    (`update: install cache hit version=... age_s=...`). The cache is bounded
    by a 180 s monotonic-tick TTL, revalidated (`releaseInfoUsableForInstall`:
    allowlist URLs, 16 MiB limits, non-zero sizes, newer version), consumed
    when an install starts, and a failed install is not cached, so Retry
    starts install without a cached release and the worker fetches fresh
    metadata inside the install phase (no separate Checking phase) instead of
    looping on a removed or changed asset. A fresh `fetchLatestRelease` in the
    install branch that reports a newer version goes through the same
    `releaseInfoUsableForInstall` check; a same/older version becomes UpToDate
    without downloading, and the release JSON parser rejects assets with
    `size=0`.
  - **Reused HTTPS connection and larger transfer buffers:** a reusable
    `AssetDownloader` keeps one libcurl easy handle for `desknx.nro` and
    `desknx_qlaunch.nsp` (`curl_easy_reset` preserves the DNS cache and live
    connections, `CURLOPT_DNS_CACHE_TIMEOUT=300`), so the NSP can reuse the
    GitHub redirect/CDN connection instead of repeating DNS + TCP + TLS.
    Receive buffer is 64 KiB (was 16 KiB) and stdio batches SD writes in
    128 KiB blocks. The Switch libcurl build uses the system `ssl` service
    (no software mbedTLS, no HTTP/2 or IPv6), so crypto is not moved into the
    worker.
  - **Busy overlay throttled to 20 Hz:** `pollUpdate(dt)` applies
    phase/revision/error changes immediately, but progress/speed/spinner
    refreshes run at 20 Hz instead of marking the frame dirty every 60 Hz
    frame. The old every-frame redraw cost 25 ms/frame on the console (40 FPS,
    ~100% of core 0). The dialog now shows **Connecting to GitHub...** before
    the first bytes, smoothed speed plus ETA while downloading, and
    **Verifying files...** at 100% while `fsync`/SHA-256/validation finish
    (in an NRO+NSP release the label appears at 100% after both assets; the
    NRO's fsync/SHA-256/validation between the two downloads runs at the
    intermediate percentage without a speed line).
  - **Transfer telemetry:** every check/download attempt logs `update: xfer
    kind=... name=... attempt=... rc=... status=... bytes=... elapsed_ms=...
    total_ms=... avg_kib_s=... dns_ms=... connect_ms=... appconnect_ms=...
    ttfb_ms=... redir_n=... redir_ms=...`; post-processing logs
    `update: download post ... flush_ms/fsync_ms/close_ms`, `update: digest ok
    name=... hash_ms=...`, `update: validate name=nro|nsp ms=... ok=...`,
    `update: replace dest=... copy_ms=... verify_ms=... ok=...`,
    `update: install begin/ok ... total_ms=...`, and `update: job begin
    kind=... core=... core_mask=...` (actual worker core). If a future log
    still shows slow downloads, `xfer` separates handshake/redirect delay from
    body throughput, SD/hash time and retry/low-speed resets.
  - **qlaunch game-launch handoff rolled back (black-screen fix):** after the
    console report that launching Metal Gear Rising (`01cbbd81cb758000`) from
    the 1.8.8 HOME menu hung on a black screen with unresponsive buttons,
    1.8.9 removes the two 1.8.7 handoff additions: the
    `appletClearAppletTransitionBuffer(0xFF000000)` call before requesting
    foreground and the manual `AppletMessage_RequestToDisplay` handling
    (`appletSetHandlesRequestToDisplay(true)` + `appletApproveToDisplay()`).
    The default libnx/AM auto-approval path used in 1.8.3-1.8.6 (where the
    old console log shows MGR-NX launching and returning HOME) is back in
    place; `qlInitHost` logs `qlaunch: display handoff mode=default`. Step
    logs were added around the launch (`launch save check`, `launch created`,
    `launch start begin`, `launch started`, `launch foreground request
    begin/ok`, `app started`, `launch done`, `resume foreground begin`) while
    existing applet message, focus state, PreselectedUser and present-stop
    logs remain. The exact cause of the 1.8.8 hang is not confirmed without
    the full session log; the rollback and step log need a console check,
    with MGR-NX as the primary regression test.
  - **Tests and versions:** host check `upspec.downloading_speed_and_cancel`
    now verifies the 20 Hz progress throttle, immediate error/revision
    handling, the 100% verifying state and cancellation, and `selftest` adds
    `update.release_cache_ttl` and `update.release_cache_revalidates` with
    overflow, no-NSP, zero-size and HTTP-URL cases (183 checks total).
    `Makefile`/`Makefile.qlaunch` use `APP_VERSION := 1.8.9`,
    `source/version.h` fallback is `1.8.9`, host `updateLatestVersion` is
    `1.8.10`. Note: updating from 1.8.8 to 1.8.9 still runs 1.8.8's old
    updater for that one transition; future updates use the fixed worker.
    Nothing here is claimed as console-verified.
- **1.8.8** is a motion/wakeup/network-help release based on the 1.8.7 console
  feedback (fade-only desktop paging, abrupt lock exit, slow wake and
  unresponsive unlock buttons, missing DNS guidance):
  - **Desktop paging (`motionspec`):** with normal animations L/R and swipe
    use a 0.24 s `easeOutCubic` slide across the content band (y 64..636, so
    the Switch selected-title line travels with the tiles), the outgoing
    desktop trails at 35% (parallax), a soft 18 px seam shadow marks the split
    (a thin classic line in Win98) and the bottom 12 px feathers into the
    static dock. With **Reduced Motion** paging now uses a short `SlideFade`
    (0.204 s): tiles glide 25% of the width and dissolve with a soft 48 px
    trailing edge while the incoming desktop fades in place, so paging still
    reads as tiles moving instead of a fade-only change. Animations off stays
    instant. The new log line `app: page start kind=... dir=... dur_ms=...
    work_ms=...` makes first-frame cost measurable on the console.
  - **Lock-screen exit animation:** unlocking (button, tap, correct password,
    finished/cancelled password setup) no longer cuts to the desktop. The last
    lock frame lifts by up to 44 px and dissolves over the destination screen
    in 0.32 s (`easeOutCubic` lift, `smooth01` fade); Reduced Motion uses a
    gentle 0.18 s fade without lift; Animations off is instant. Input to the
    desktop is ignored during the exit and a held unlock button is
    synchronised so it cannot launch a tile afterwards. The lock wallpaper is
    also cached at 1280×720, avoiding a full bilinear rescale on every lock
    redraw/wake. Logs: `app: lock exit start dur_ms=...`,
    `app: lock exit done`.
  - **Wake and unlock responsiveness:** the wake frame still ignores stale
    buttons held from before sleep, but a fresh `touchDown` on that frame now
    arms the tap so its `touchUp` unlocks on the next frame, and a finger that
    only rests on the screen through sleep (`touchHeld` without `touchDown`)
    does not. Extra lifecycle events in the next 0.5 s (a second foreground/
    focus event, dock/handheld) are coalesced into the same resume: they no
    longer swallow a fresh press or run another full poll. The full service
    refresh is deferred until after the first frame/lock entry (about 0.35 s)
    instead of blocking the first wake frame; logs
    `app: wake first_frame work_ms=... lock=...`. In qlaunch, foreground/
    focus confirmation clears a stale sleeping render gate, and the HOME
    button (plus SL/SR and other controller-specific buttons in the "extra"
    bit) now counts as "any button" on the passwordless lock screen.
  - **Network/DNS help and read-only current DNS:** a new **Сеть и DNS /
    Network & DNS** overlay explains how to configure DNS on Switch 1 (the
    stock System Settings live inside qlaunch, which DeskNX replaces in
    HOME-menu mode), shows the active network profile and DNS read-only
    through `nifm:u` (automatic/manual, primary/secondary or an honest
    "Unavailable/no active connection" state) and adapts to the launch mode.
    In HOME-menu host mode it offers **Return to system launcher** (Close
    stays focused by default; the confirmation's Cancel returns to the guide)
    and the confirm text now explains how to reach Internet settings and how
    to restore the DeskNX HOME menu with R from the NRO. DeskNX never writes
    DNS or Wi-Fi settings and does not fake system toggles; manual DNS editing
    is planned for 1.9.0 only after console validation. The guide opens from
    Settings -> System row 3 (renamed **Switch system settings (Wi-Fi, DNS)**),
    from the new last System row **Network & DNS: how to set up**, and from
    Switch functions row 0, which is now preceded by an explanatory Wi-Fi/DNS
    card. SAMS `0x0b` is documented honestly as System Update only.
  - **Settings readability:** Settings now shows 9 rows at once with a
    scrollbar and a two-line description of the focused row at the bottom
    (descriptions existed before but were visible only in Quick Settings),
    and Quick Settings mentions where Wi-Fi/DNS are changed. Reduced Motion
    labels/descriptions were updated to match the new motion behaviour; with
    Animations off toasts also appear/disappear without a fade or shift.
  - **Tests and versions:** new host scenario `motionspec` checks normal/
    Reduced Motion/off desktop paging (frame counts, old-layer source shift,
    static chrome, backward direction and seam shadow, late reduced frame
    dissolve/soft edge, mid screenshots), lock exit timing and mid frames in
    all three modes, and input blocking/held-A safety. `lockspec`
    adds wake-burst fresh press, touchDown arming on the wake frame,
    touchHeld-through-wake safety, HOME and Extra button unlock, and deferred
    wake refresh. `systemspec` covers the read-only DNS states (automatic/
    manual/unavailable), both guide entry points and the host return/cancel
    flow. `Makefile`/`Makefile.qlaunch` use `APP_VERSION := 1.8.8`,
    `source/version.h` fallback is `1.8.8`, host `updateLatestVersion` is
    `1.8.9`. All 1.8.8 Switch-side changes still need the console checklist
    in `docs/TESTING.md`; nothing here is claimed as console-verified.
- **1.8.7** is a user-journey release based on console feedback and an
  independent user-perspective UX audit:
  - **Desktop context menu cleaned up:** a normal tile menu now contains only
    Launch (or **Close game** for a suspended running game, replacing Launch
    instead of duplicating it), Favorite, Cover style, Details and Remove from
    desktop. **Move to desktop...** and **Size...** appear only while edit mode
    is active, opened with X on a tile (or by a short touch tap on a tile in
    edit mode). **Rename** and **SteamGridDB cover** moved to the Library:
    they are buttons in the details drawer for the selected item and entries in
    the Library Y/... menu. Touch drag in edit mode still moves tiles, and
    pressing A on a desktop widget now opens its Details instead of a size
    chooser outside edit mode. The menu panel measures labels from their real
    text widths so long RU labels are no longer ellipsized.
  - **Suspended game glow:** a game still running behind the DeskNX HOME menu
    gets a strong green/mint halo around its card on the desktop and in the
    Library grid, on every theme, animated with the glow timer and independent
    of which card has focus. It disappears when the game is closed or exits.
  - **Lock screen settings:** Settings -> System has a master **Lock screen**
    toggle (row 8), a separate **Password** toggle (row 9; On starts the 4-8
    press D-pad setup and enables the lock screen, Off removes the password
    while keeping the lock screen on) and **Lock now** (row 10). By default the
    lock screen has no password:
    the prompt says "Tap the screen or press any button", and tapping anywhere
    or pressing any button unlocks. Password setup still stores only salted
    SHA-256; lock tests cover enabling from Settings, the password toggle,
    any-button unlock and the no-password wake path.
  - **Swipe / Reduced Motion:** with Reduced Motion on (the console config used
    for feedback), desktop paging via swipe or L/R now uses a visible gentle
    crossfade of about 0.20 s (was ~0.11 s, which felt instant on Win98); other
    Reduced Motion transitions keep the short fade. With Reduced Motion off,
    desktop paging still slides the content strip for 0.20 s; with Animations
    off everything is instant. L/R and swipe use the same transition.
  - **qlaunch game-launch handoff and black bars:** before requesting foreground
    for a game (new launch and resume), qlaunch host clears the system applet
    transition buffer with `appletClearAppletTransitionBuffer(0xFF000000)`
    (opaque black) and logs the
    result (`qlaunch: transition buffer cleared stage=launch|resume`).
    `AppletMessage_RequestToDisplay` (51) is enabled in `qlInitHost()` with
    `appletSetHandlesRequestToDisplay(true)` (`qlaunch: request-to-display
    handling`) and approved with `appletApproveToDisplay()` (`qlaunch: approve
    display`), and every incoming applet message is logged as `qlaunch: applet
    msg=<n> focus=<state>`.
    `qlSetForeground` logs the focus state, successful PreselectedUser pushes
    log `qlaunch: preselected user parameter sent uid=...`, and main logs
    `main: present stopped for foreground handoff` once. The Launching overlay
    fill is now fully opaque and the app waits 0.18 s before blocking in the
    launch call, so the last buffer presented to the compositor is the finished
    dark launch screen instead of a half-faded desktop frame. These changes are
    meant to remove leftover home-menu/transition frames or letterboxed bars at
    game start; if the bars still appear, the new log shows which applet
    messages and display approvals arrived, and the console checklist asks for
    exact timing plus a photo. This still requires real-console verification.
    **Rolled back in 1.8.9:** the transition-buffer clear and manual
    RequestToDisplay approval were removed after a hard black screen when
    launching MGR-NX from the 1.8.8 HOME menu; the opaque launch screen, 0.18 s
    wait and step logs remain (see the 1.8.9 section above).
  - **Profile on launch:** in qlaunch host, game launches use the profile
    selected in the top bar; `selectProfile` stores `selectedProfileUid`,
    `executeLaunch` passes it to `launchGameAs` and `qlLaunchApplication` sends
    it as `PreselectedUserArgument` when the game accepts a user (the 1.8.3
    console log showed the launch UID changing to the newly selected profile).
    The new log line `qlaunch: preselected user parameter sent uid=...` makes
    this explicit in future logs.
  - **UX audit fixes:** Power menu Reboot/Shutdown now require a confirmation
    dialog with Cancel focused by default (Sleep stays immediate); the UI scale
    row is a Choice row so touch/toggle works correctly; the profile-picker
    title-override warning is no longer clipped; confirmation dialogs show
    "A / B — cancel" when Cancel is focused; the details drawer shortens its
    preview slightly for 3-row action grids so the Homebrew path stays visible;
    double-tapping a Library game resumes/launches it instead of triggering the
    first drawer action (which could close a suspended game).
  - **Tests and versions:** host checks added for Library Rename/SteamGridDB
    actions, lock Settings toggle and any-button unlock, touch edit-tap tile
    menu, and Power reboot confirmation; existing host scenarios stay green.
    `Makefile`/`Makefile.qlaunch` use `APP_VERSION := 1.8.7`,
    `source/version.h` fallback is `1.8.7`, host `updateLatestVersion` is
    `1.8.8`. All 1.8.7 Switch-side changes (handoff logs, lock/layout/glow,
    swipe fade, power confirm) need a console smoke test.
- **1.8.6** fixes background qlaunch rendering, makes the GitHub updater more
  resilient to slow networks and adds a live log mirror for FTP diagnostics:
  - **qlaunch host: no rendering behind a running game:** the 1.8.3 qlaunch
    console log showed `qlaunch: background` after a game launch, yet DeskNX
    kept rendering and presenting frames for the whole game session and logged
    `main: perf` every 2 s because `menuHostShouldRender()` still returned true
    from a stale `appletGetFocusState() == InFocus` focus state. The render gate
    now returns only `qlForeground_` (with an early false while an applet or
    sleep is active). Focus-state synchronisation from the 1.8.3
    boot/black-screen fix stays in `qlInitHost()`, `qlRequestForeground()` and
    the `menuHostPoll()` safety net when no game or applet is active, or when a
    game is suspended behind HOME (`qlAppSuspended_`) after an applet finishes,
    so a missed foreground message still recovers instead of leaving a black
    screen. With a game in the foreground qlaunch no longer draws or logs `main: perf`,
    removing needless load, battery drain, log noise and potential compositor
    issues, while rendering behind a suspended game and after HOME works as
    before.
  - **GitHub updater on slow networks:** `CURLOPT_CONNECTTIMEOUT_MS` is raised
    from 7 s to 20 s, the API check timeout from 15 s to 30 s per attempt (still
    2 attempts), asset downloads get up to 2 attempts with a fresh connection
    (`CURLOPT_FRESH_CONNECT`) on transient network/timeout errors (and 429/5xx),
    the low-speed timeout goes from 30 s to 45 s and the overall attempt timeout
    from 300 s to 600 s. Cancellation between attempts, temp-file cleanup and
    all existing HTTPS/URL/size/digest/NRO/NSP checks are preserved. Logs now
    include `attempt=N` in `update: download begin ...` and `update: download
    fail ... rc=... bytes=...`, a new `update: download retry name=...
    attempt=N` line, while the existing `update: download ok ... bytes=...`
    and `update: digest ok ...` lines are kept; check attempt logs are kept as
    before. The transient retry policy (including partial-file errors) lives in
    the pure host-tested `source/update_retry.h`. Release metadata and digests
    are unchanged, and the manual update path via `/switch/de/...` and Menus &
    launcher remains.
  - **Live log for FTP (`desknx-live.log`):** in qlaunch host mode the main
    `desknx.log` is held open by the process, so FTP cannot download it while
    DeskNX is running. `source/log_ring.h` provides a pure line-aligned 64 KiB
    tail buffer, and `source/log_switch.cpp` keeps it in memory, writing a
    closed file `sdmc:/switch/DeskNX/desknx-live.log` at startup, about every
    15 seconds when new lines arrived (the main loop calls `logTick()`, so lines
    written just before qlaunch waits in the background still reach the file;
    a completely quiet unchanged log is not rewritten) and on shutdown, with
    the header `=== <app> <version> live log snapshot (tail) ===`
    (for example `=== DeskNX 1.8.6 live log snapshot (tail) ===`) followed by
    that tail. The main loop calls `logTick()` for the periodic refresh; the
    ring copy is protected by a libnx mutex, the file is closed immediately and
    is available over FTP while qlaunch runs. The write is best-effort (SD
    errors are ignored), allocation-free and crash handlers skip the ring and
    live snapshot so the crash path only writes the main log; the main
    `desknx.log` with 512 KB rotation to `desknx-prev.log` and stderr mirroring
    stay as before. The snapshot also works in NRO mode, but the main scenario
    is the qlaunch host.
  - **Tests and versions:** there are no new host scenarios (the changes are in
    Switch, libcurl and log modules), but `selftest` adds `logring.*` checks
    for the tail buffer and snapshot timer and `updateretry.*` checks for the
    transient curl/HTTP retry policy; existing host tests stay green, while the
    Switch/libcurl/log integration changes need CI builds and a console smoke
    test. `Makefile` and `Makefile.qlaunch` use `APP_VERSION := 1.8.6`, the
    `source/version.h` fallback is `1.8.6`, and the host harness
    `updateLatestVersion` is `1.8.7`.
- **1.8.5** makes the stock Switch applets in the qlaunch HOME-menu host
  asynchronous and more robust:
  - **Asynchronous stock applets in the qlaunch host:** in DeskNX HOME-menu host
    mode (`-DDESKNX_QLAUNCH`), the Album, Controllers, Mii editor and User Profile
    applets opened from **«Функции Switch» / “Switch functions”** now start
    asynchronously through bounded-wait helpers `qlCreateForegroundApplet` /
    `qlStartForegroundApplet` (2 s timeout for create/start) and
    `libappletArgsPush` / `libappletPushInData`, without blocking libnx helpers.
    `openGallery`, `openControllersMenu`, `openMiiEditor` and `openUserProfile`
    return true right after a successful start, while the UI loop and
    `menuHostPoll` keep running. HOME during a stock applet asks it to close and
    returns to DeskNX; when an applet finishes, `qlFinishAppletHolderIfDone`
    joins/closes the holder, logs `qlaunch: applet finished kind=...`, keeps the
    ql request/PhotoViewer override cleanup for Homebrew only, and requests
    foreground again. A start failure logs a WARN with the error code, clears the
    holder and shows the existing “unavailable” toast; launching another applet
    while one is active is rejected with a WARN. The applet kind
    (None/Homebrew/Album/Controllers/Mii/Profile) is tracked and logged as
    `qlaunch: stock applet started kind=...` and
    `qlaunch: applet finished kind=... path=... exitRequested=...`. In NRO /
    title-override mode the behavior is unchanged: synchronous libnx helpers and
    `skipWakeOnce_`, because the stock applet takes the screen and DeskNX is
    suspended there. The UI itself is unchanged (same items and toasts); only
    the qlaunch host robustness and logs change.
  - **Stock applet argument policy:** new pure host-compatible header
    `source/stock_applet_args.h` (namespace `desknx::stockapplet`) holds the
    constexpr version and argument policy: `hidLaVersion` (0x8 on 11.0.0+, 0x7 on
    8.0.0+, 0x5 on 6.0.0+, 0x4 on 3.0.0+, else 0x3), `friendsLaVersion` (0x10000
    on 9.0.0+, else 1), `friendsUsesV1Arg` (below 9.0.0),
    `miiAppletInputVersion` (4 on 10.2.0+, else 3) and `hidUsesV3Arg` (below
    8.0.0).
  - **Tests:** `selftest` adds `stockapplet.*` checks for that policy; the UI
    stays the same and the existing host scenarios pass.
- **1.8.4** polishes the HOME-menu host and desktop touch controls:
  - **Confirm before replacing the suspended game:** when a game is suspended
    behind the DeskNX HOME menu and you launch another game, DeskNX now asks
    first — **«Запуск этой игры закроет <название запущенного приложения>.
    Запустить?» / “Launching this game will close <running app>. Launch
    anyway?”** — with Cancel focused by default. Confirming launches the new
    game and closes the old one (graceful exit request, terminate fallback);
    cancelling leaves it suspended. Launching the same game resumes it without
    a prompt. The confirmation appears only when DeskNX is the HOME-menu host;
    in NRO/title-override mode HOS owns the suspended application.
  - **Close application in the desktop context menu:** when a game is running
    but suspended behind DeskNX, its desktop card context menu gains a
    destructive **«Закрыть приложение» / “Close application”** item (also in
    the library item menu). It opens a confirmation with Cancel focused by
    default and asks the qlaunch backend to close that exact application
    through `Platform::closeSuspendedHomeApp`; the item is absent for other
    cards and when nothing is suspended.
  - **Swipe between desktops:** a mostly horizontal touch swipe across the
    desktop content flips to the next (left) or previous (right) desktop on
    release, respecting the “Wrap desktops” setting. Vertical scrubs and short
    swipes neither switch desktops nor launch tiles or trigger long-press edit
    pickup; slide transitions now honour the travel direction both ways.
  - **Tests:** new `deskspec` covers desktop swipe left/right, wrap, ignored
    vertical scrub, resuming the same suspended game without confirmation,
    launch-closing confirmation/cancel, closing a suspended game from the
    context menu with cancel protection, and verifying the close item is
    absent for other cards; `dnd.short_swipe_ignored` now uses a below-threshold
    scrub so it does not page desktops.
- **1.8.3** fixes the HOME-menu black screen, adds stock Switch functions, a themed lock screen and audit fixes:
  - **HOME-menu black-screen fix:** after reboot Atmosphère may consider qlaunch
    already focused and never deliver `AppletMessage_ChangeIntoForeground`.
    DeskNX previously waited for that message before rendering (`qlForeground_`
    stayed false), so the screen stayed black. Host mode now seeds and syncs
    the foreground gate from `appletGetFocusState()` on startup, after
    foreground requests and in the host poll, so the first frame is rendered
    and presented again. Wake/sleep also syncs the gate and reports the new
    `LifecycleWake` event.
  - **Stock Switch functions:** Settings → System has a new **«Системные
    настройки Switch» / “Switch system settings”** row, and a new **«Функции
    Switch» / “Switch functions”** settings section adds stock Switch System
    Settings, System Update, the stock HOME menu, Album, Controllers, the Mii
    editor and the selected user's profile page. On retail Switch System
    Settings and System Update are built into stock `qlaunch` (the standalone
    `set` applet is not present on retail): in applet mode DeskNX sends SAMS
    request `0x0b` (opens the system settings screen / System Update) or
    `0x02` (returns to the stock HOME menu); in HOME-menu host mode it explains
    the limitation and offers to disable autostart and reboot into the system
    launcher; title-override (Application) mode explains that applet mode is
    required.
  - **Menus & launcher moved to Settings:** the sixth Tools card was removed;
    installing/updating/removing `hbmenu.nro` and the HOME-menu package now
    lives in **Settings → System → «Меню и лаунчер» / “Menus & launcher”**.
    Tools now contains five cards (Power, Arrange, Add Widgets, Quick
    Settings, Diagnostics).
  - **Themed lock screen:** optional lock on boot, after wake and from Settings
    (rows renamed in 1.8.7 to **«Экран блокировки»**, the **«Пароль»** toggle and
    **«Заблокировать сейчас»**; 1.8.8 adds the smooth exit animation and
    HOME/extra-button unlock). Without a password A or a tap unlocks; an
    optional password is a 4–8 press D-pad gesture stored only as a salted
    SHA-256 digest (`lockSalt`/`lockHash`/`lockLength` in config, never the
    presses). Wrong entries shake/flag, setup asks for the gesture twice, the
    locked screen requests sleep after 20 s idle (really sleeps in HOME-menu
    host mode; NRO mode cannot hold sleep), and boot/wake relock when the
    option is on. Wake-only events still swallow held input, and NRO tick-gap
    wake detection is suppressed after known stock applet launches. Each theme
    chrome has its own original sign-in layout
    (Glass card, SOCOMA frosted card, classic Win98 dialog, macOS login,
    PSP panel, Switch flat card, PS Vita glass card) showing clock/date,
    battery and the selected profile avatar/initial.
  - **Audit fixes:** stale Settings row counts made the lower System rows
    (Component status, Reset settings) and About's Exit / Return to system
    launcher row unreachable by controller navigation; counts now match the
    actual row lists. Wake detection for the lock screen works in both host
    (`applet-message 26`) and NRO mode (multi-second poll gap). New host
    scenarios `systemspec` and `lockspec` plus `lock.*` self-tests cover the
    stock function paths, host return confirmation, lock setup/unlock/wrong
    password/mismatch/wake/auto-sleep and every themed layout.
- **1.8.2** adds in-app updates and a console serial (PRODINFO) check:
  - **Update from GitHub (Settings → System / About):** the new **«Обновление из
    GitHub» / “Update from GitHub”** row opens an updater screen that queries the
    latest DeskNX release on GitHub, compares versions and downloads
    `desknx.nro` + `desknx_qlaunch.nsp` in the background with progress and
    cancel support. The download is restricted to HTTPS release URLs of
    `truegromle-boop/SWIDESKNX`, checked against size limits, NRO header/NACP
    title and NSP PFS0 structure, and verified against the release asset's
    SHA-256 digest when GitHub provides it. On success it atomically replaces
    `sdmc:/switch/de/desknx.nro` and `desknx_qlaunch.nsp`; if `hbmenu.nro` is a
    DeskNX copy it is updated too, and if the HOME-menu package is installed its
    `atmosphere/contents/0100000000001000/exefs.nsp` is updated as well. Close
    and relaunch DeskNX (or reboot in HOME-menu host mode) to use the new
    version. Errors (offline, GitHub rate limit, corrupt download, digest
    mismatch, SD write failure) are shown with a Retry action and leave the
    previous version in place or clearly warn about partial updates.
  - **Console serial / PRODINFO blanking check:** Settings → System now has a
    **«Серийный номер» / “Console serial”** status row and the Runtime
    Diagnostics panel/report include the same check (`serial_status`,
    `serial_masked`). DeskNX reads `setsysGetSerialNumber` (cal0/PRODINFO) and
    classifies it: a valid console serial is shown masked (`XAW…452`, never the
    full number); an empty/all-zero number or the Atmosphère/Incognito
    placeholder `XAW00000000000` is reported as **«Затёрт» / “Blanked”** in the
    warning colour; a malformed serial or failed check digit is reported as
    **«Некорректный» / “Invalid”**. A blanked PRODINFO can break networking and
    online services, so the row warns about it.
  - **Tests/build:** `selftest` covers version comparison, asset URL policy,
    GitHub release JSON fixtures, SHA-256 vectors, NRO/NSP file validation and
    serial status classification (ok/blanked/invalid); host `upspec` covers
    check, install, up-to-date, check/install errors with retry and busy cancel;
    `serialspec` covers normal/masked, blanked and invalid serial states in the
    Settings row, Diagnostics panel and saved report.
- **1.8.1** adds the optional **HOME-menu (qlaunch) replacement package**:
  - **DeskNX as the HOME menu:** **Меню и лаунчер / Menus & launcher** (since
    1.8.3 in Settings → System; previously a Tools card) installs, updates and
    removes the Atmosphère ExeFS override
    `atmosphere/contents/0100000000001000/exefs.nsp` from
    `sdmc:/switch/de/desknx_qlaunch.nsp` (built by `make -f Makefile.qlaunch`).
    Installation also copies the bundled fonts and a patched hbloader helper to
    `sdmc:/switch/DeskNX/qlaunch/` and makes DeskNX `sdmc:/hbmenu.nro` (previous
    file kept once as `hbmenu.nro.bak`). A foreign HOME-menu override is moved to
    `0100000000001000.desknx-backup` and restored when DeskNX is removed. Changes
    apply after a reboot.
  - **Return to the system launcher:** while DeskNX runs as the HOME menu, the
    Power menu, the menu setup screen and Settings → About offer **«Вернуться в
    системный лаунчер» / “Return to system launcher”**. It disables DeskNX from
    HOME-menu autostart (removes our override / restores the backup) and reboots
    into the system launcher; settings, files and `hbmenu.nro` stay on the SD
    card. The NRO-mode Power menu keeps Reboot / Shutdown / Exit and no fake
    sleep row.
  - **Games and Homebrew in the HOME menu:** games are started, resumed and
    terminated via `IApplicationCreator` with save-data precreation and a
    preselected console profile; HOME, sleep/wake, shutdown and reboot requests
    are handled through applet/SAMS messages (sleep appears only in host mode).
    Homebrew launches through Atmosphère's hbloader served temporarily as the
    PhotoViewer applet (a loose-file override written only for the launch and
    removed afterwards); DeskNX itself acts as the `hbmenu.nro` chain-loader via
    `qlaunch_next.txt` + `qlaunch_chain.pid`, so the real Album is preserved.
    Homebrew runs in **applet mode** (no full-RAM application mode yet) — stated
    honestly in the UI.
  - **Risks and recovery:** the confirmation warns about CFW/ban risk and says
    how to recover: with the console off, delete
    `atmosphere/contents/0100000000001000` (and
    `atmosphere/contents/010000000000100D/exefs` if a Homebrew launch was
    interrupted), or use the return button inside DeskNX.
  - **Tests/build:** host `homespec` covers install/update/remove, default
    Cancel protection, platform errors, host-mode Sleep/no-Exit and the
    return-to-system-launcher flow (autostart disabled + reboot requested);
    `selftest` covers PFS0 parsing and the NPDM applet patch
    (`source/qlaunch_assets.h`, also checked against the console `hbl.nsp`);
    CI builds and uploads `desknx_qlaunch.nsp` alongside `desknx.nro`.
- **1.8.0** is the first platform-quality step of Stage 2 and adds the
  "DeskNX as the menu" integration:
  - **Homebrew Menu (hbmenu) integration:** the **Меню и лаунчер / Menus &
    launcher** screen (Settings → System since 1.8.3, initially a Tools card)
    inspects `sdmc:/hbmenu.nro`,
    installs or updates DeskNX there (the previous file is preserved once as
    `hbmenu.nro.bak` and later updates never overwrite that backup) and can
    restore it. After installation, holding **R** while starting any game makes
    Atmosphère open DeskNX as the Homebrew Menu with full title-override access.
    The screen states honestly that this replaces the Homebrew Menu, not the
    system HOME menu (`qlaunch`): sleep, screenshots and system settings stay
    in HOS, and an NRO cannot replace `qlaunch`. The Switch backend streams the
    copy with fsync + atomic rename and recognises an existing DeskNX copy by
    size/hash (or NACP title) so a stock hbmenu is always backed up first.
  - **Defaults-safe confirmation dialogs:** confirmation dialogs now really
    honour their focused button on controller input — A on the default-focused
    Cancel cancels instead of confirming a destructive action; Left/Right moves
    focus explicitly to Confirm/Cancel. This applies to delete-from-console,
    desktop deletion, reset and hbmenu install/restore confirmations.
  - **Lifecycle events:** `Platform::pollLifecycle()` reports focus lost/gained
    (HOME/sleep resume), dock/undock and performance-mode changes. On resume or
    a dock change DeskNX refreshes the clock/system info, recentres gyro
    parallax and discards a button/touch held from the old session so stale
    input cannot launch a tile on the first visible frame. The Switch backend
    polls `appletGetFocusState`, `appletGetOperationMode` and
    `appletGetPerformanceMode`.
  - **Bounded resources / OOM degradation:** new `source/resource_limits.h` caps
    discovered games at 512 and Homebrew at 256 (plus the six fixed widgets),
    caps config item-state entries at 1024 and shares the 4 MiB config guard.
    Extra items are skipped with a toast and `scan: library cap reached` log
    line instead of growing memory without limit; the `stress` scenario checks
    the caps with 600 game + 300 homebrew fixtures.
  - **Modular backend contract tests:** TSV cache parsing/formatting moved out
    of the Switch monolith into pure `source/switch_cache_codec.h` (strict
    numeric parsing, hex keys, safe `sdmc:/switch/*.nro` paths, `v1` file-list
    header, field sanitisation); `selftest` covers round-trips, corrupt/unsafe
    lines and file caps, and exercises `NroScanner` on a nested fixture tree
    including the depth limit. New `menuspec` and `lifecycle` scenarios cover
    the hbmenu flow (cancel/install/restore/error) and resume/dock input safety.

## Features

- **First run & Desktop.** A short onboarding picks interface language, theme
  and UI scale (all changeable later in Settings). The home screen is
  game-first: after the first scan up to six installed games/homebrew are
  placed automatically; widgets stay opt-in via **Tools → Add Widgets**. The
  desktop is a 6×3 cell grid with up to 12 named desktops, per-desktop
  wallpapers, last active desktop restored, and free cells invisible until edit
  mode.
- **Cards.** Games, Homebrew and widgets are distinct object types. Six sizes
  (`1×1`, `2×1`, `3×1`, `2×2`, `3×2`, `2×3`) with size-adaptive composition,
  rounded cover-first tiles, gradient legibility, animated flowing selection
  glow, and themed fallback covers. The desktop tile menu (X) contains Launch
  (or **Close game** for a suspended running game), favorite, cover style,
  details and **remove tile** (does not uninstall games or delete files);
  **Move to desktop…** and **Size…** appear only in edit mode (X on a tile or
  a short touch tap in edit mode), while Rename and **SteamGridDB cover…**
  live in the Library details drawer and item menu.
- **Library.** Full-width 4-column card grid (12 cards visible at 1280×720)
  with a compact single-row toolbar: search, filter chips with counts (All /
  Games / Homebrew / Widgets / Favorites / Recent; L/R cycles them from the
  controller), sort (name / recent / size), refresh, and a details toggle. The
  opaque details drawer overlays the right side and can be opened from the
  toolbar (controller or touch), navigated with the D-pad, or closed with the
  X button; actions are Launch / Close game (for a suspended game), Favorite,
  Add to desktop, Rename, **SteamGridDB cover** and Details (Homebrew has no
  SteamGridDB; widgets omit game-only actions). The library item menu (X/More)
  also offers Rename, SteamGridDB cover and **Delete from console…** for games
  and homebrew (destructive confirmation; uninstalls the title or deletes the
  NRO file from the SD card). Result
  merging is incremental and never wipes covers, favourites or layout. Recent
  lists items with a recorded launch newest first; unavailable/broken items
  stay visible with an explanation and sizes come from the system/FS only.
- **Covers via SteamGridDB.** Add your own SteamGridDB API key in
  **Settings → System → SteamGridDB API key…**, then open the item menu and
  choose **Обложка SteamGridDB…** / **SteamGridDB cover…**. Pick the matching
  game, browse Grid or Hero artwork, apply it, or reset to the installed icon.
  Cover files are cached on SD (`sdmc:/switch/DeskNX/covers/<titleid>.img`) and
  keep working offline after download. Without a key or network the picker
  says so instead of inventing artwork.
- **Widgets.** Clock (digital, analogue, and a month calendar on the right
  starting from 2×1; 2×2/3×2/2×3 combine the clock, analogue face and a
  full-height month calendar), Battery (console % plus Joy-Con L/R charge and
  charging state), Memory, Storage, Network (connection type, IP, Wi-Fi signal,
  Bluetooth adapter state and Bluetooth controller count) and Controllers
  (extra controllers with one Joy-Con L/R section — no duplicate charge rows).
  Readings are shown as “Unavailable” rather than fabricated when a service is
  missing.
- **Motion & focus.** The main loop is capped at 60 Hz. Transitions render the
  target frame once and composite two pre-rendered buffers: during desktop
  slides the content band (y 64..636, including the Switch selected-title line)
  moves while the top bar, profile chip, quick buttons and dock stay fixed;
  the outgoing desktop trails at 35% and a soft seam/bottom feather hides the
  split. Reduced Motion desktop paging uses a shorter `SlideFade` (tiles glide
  25% of the width and dissolve, incoming desktop fades in place); overlays,
  screen changes and wallpapers use a short crossfade (NEON blend on Switch,
  scalar fallback on host). The desktop cards/widgets are cached on a
  transparent layer and the library grid is cached, so the soft glow selection
  and edit guides draw as light overlays. Config writes are debounced to
  SD-idle frames and icons are decoded only while the UI is quiet. Focus is
  reachable with a controller across cards/widgets, the top bar (Up from the
  top row) and the dock (Down from the bottom row / last settings row).
  **Animations off** makes everything instant (including toasts); **Reduced
  Motion** uses a short gentle fade for screen changes and the lock exit,
  keeps the short tile glide + dissolve for desktop paging, removes card
  morphs/focus scaling/scroll animation and leaves gyro parallax at a gentler
  0.85× amplitude with slower smoothing. **Live wallpaper (glow & parallax)**
  turns the wallpaper glows/light waves on/off and enables the six-axis
  background parallax when on (up to ±26/±16 px; plain static background when
  off; Animations off also disables parallax). Selection uses a flowing
  accent→accent2 glow with a travelling sheen on every theme, including Win98
  (overlay highlight over flat chrome). Holding a finger on a desktop tile for
  ~2 seconds picks it up for drag-and-drop; a horizontal swipe across the
  desktop pages to the next/previous desktop, while a vertical scrub does not
  launch or move tiles. The lock screen exit lifts and dissolves the lock frame
  over the destination (0.32 s; Reduced Motion fade 0.18 s; off instant) and
  ignores desktop input until it finishes.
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
    rounded panels and cards (including light library cards with dark text),
    red/yellow/green window controls (traffic lights) on settings and overlays,
    Apple system accent colours and pastel wallpaper.
  - **PSP Wave** (id `psp`, formerly “PSP XMB”) — flat dark navy panels with
    thin blue rules and solid selection colours (no invented glass gloss on
    chrome, no gradient accents), dark flat widget cards and a blue/cyan wave
    wallpaper. Renamed honestly to “PSP Wave”: it is a flat wave-styled
    theme, not a structural clone of the XMB category layout.
  - **Switch (Nintendo Switch HOME-inspired)** — flat Basic Black charcoal
    background, nearly square game tiles and widgets with thin light frames,
    bare top bar without pills, circular bottom-row icons with a neon cyan
    active ring, selected game title in neon cyan above the tile row, and solid
    Joy-Con accents (Neon, Red, Blue, Green, Yellow, Purple).
  - **PS Vita (LiveArea-inspired)** — bright blue sky-and-clouds wallpaper,
    clean translucent white glass panels, glossy full-bleed artwork cards
    (the cover icon or a vivid diagonal-ribbon fallback with a large glyph fills
    the whole tile; no inset circular bubble), a readable bottom title scrim,
    accent selection ring around the tile and solid Apple-style accent colours.
  - **Custom interface fonts** — drop `.ttf` files (for example free fonts
    from Google Fonts) into `sdmc:/switch/DeskNX/fonts` and pick one in
    Appearance → “Interface font”; Inter remains the built-in default and a
    missing/broken file falls back to Inter.
  - **Aurora, Sunset, Mint, Mono** — glass themes with gradient accent colours.
  Each theme has a matching procedural wallpaper and the accent picker adapts
  to the theme (solid Apple system colours for SOCOMA/macOS/Vita, classic
  solid colours for Win98, gradient accents for the glass themes). Text on
  accent-filled controls picks the higher-contrast foreground automatically
  (WCAG ratio check covered by the host self-test).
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
- **Top bar shortcuts.** The left control is the profile chip (avatar/initial +
  name; opens the profile picker). The centre control is the active desktop
  with previous/next arrows. Quick buttons open the system Album
  (`albumLaShowAllAlbumFiles`), the controller/Joy-Con applet
  (`hidLaShowControllerSupport`) and DeskNX Settings. The clock/date and
  battery/network readout on the right are passive text/icons (no fake button
  pills); light themes place them on a slim frosted strip, dark themes on the
  wallpaper scrim. The top bar is controller-focusable: press Up from the top
  row, move with Left/Right, confirm with A, leave with Down or B. If an applet
  is refused in the current mode, a toast explains it.
- **Dock and Tools menu (L3 or dock “Tools”).** The bottom dock has four tabs:
  Desktop, Library, Desktops and Tools (Settings lives only in the top bar).
  Tools contains five cards: Power (Reboot, Shutdown, Exit; as the HOME-menu
  host it instead offers Sleep, Reboot, Shutdown and «Вернуться в системный
  лаунчер» — sleep is omitted in NRO mode because an NRO cannot hold it, use
  the Power button), Arrange / Edit, Add Widgets, Quick Settings (theme,
  wallpaper, animations, Reduced Motion, desktop manager, full Settings) and
  Runtime Diagnostics. Installing/updating DeskNX as `sdmc:/hbmenu.nro` or as
  the HOME-menu `qlaunch` override lives in **Settings → System → Меню и
  лаунчер** (see below).
- **Quick Settings.** Theme, active desktop wallpaper, Animations, Reduced
  Motion, Desktop manager entry and a shortcut to full Settings; every change
  applies immediately with a toast/updated value. System Wi‑Fi/DNS/Bluetooth
  switches are not available to apps, so no fake toggles are shown — a note
  points to Settings → «Функции Switch» and its Wi-Fi/DNS guide card.
- **Settings.** Compact sidebar list + wide content panel (9 rows visible at
  once with a slim scrollbar and a two-line description of the focused row at
  the bottom). Sections: Appearance (theme, theme-scoped accent, wallpaper,
  gallery picker, language, animations, Reduced Motion, live wallpaper (glow &
  parallax), 24-hour clock, interface font, UI scale Standard/Large), Workspace
  (desktop manager, rename/add/delete, wrap desktops, anchored context panels,
  bottom key hints, fixed 6×3 grid), System (refresh, version, **Update from
  GitHub**, **Switch system settings (Wi-Fi, DNS)** guide, firmware, launch
  mode, nickname, serial-number check, **lock screen** toggle / password /
  lock now, **Menus & launcher**, memory/SD, SteamGridDB key, **Diagnostics**,
  component summary, reset all settings, **Network & DNS: how to set up**),
  Controls guide, **Функции Switch / Switch functions** (Wi-Fi/DNS info card
  plus the system-settings guide, System Update, stock HOME menu, Album,
  Controllers, Mii editor, user profile) and About (version + build id,
  repository, **Update from GitHub**, reset appearance, Exit / Return to
  system launcher). Lists longer than nine rows snap-scroll and keep the
  focused row visible.
- **Network/DNS guide (read-only + path to stock settings).** On retail
  Switch 1, Wi-Fi/DNS/date/System Update live inside the stock qlaunch, so
  DeskNX cannot open Internet Settings directly as the HOME menu. The Network
  & DNS overlay shows the active profile's current DNS read-only
  (`nifmGetCurrentNetworkProfile`, automatic/manual or an honest Unavailable
  state), gives step-by-step Wi-Fi and wired DNS instructions, and in
  HOME-menu mode offers **Return to system launcher** (with Cancel by default
  and guidance on restoring the DeskNX HOME menu via R). DeskNX does not write
  DNS or Wi-Fi profiles; manual DNS editing is a 1.9.0 candidate after console
  validation.
- **Runtime Diagnostics.** Two-column live view: build (version + git id),
  renderer, FPS with frame-work avg/p95/max and slow-frame counter, library and
  scan counters, process memory, SD space, network, controllers, firmware,
  console serial status (ok/blanked/invalid, masked), launch/profile mode,
  appearance/safe-mode status; cache inventory by
  category (icons, wallpaper thumbs, previews, user covers, metadata) with
  **Clear cache** (keeps user-applied covers) and **Save report**
  (`sdmc:/switch/DeskNX/diagnostics.txt` for bug reports). Controller: ←→ picks
  an action, A runs it, B closes; unknown values read “Unavailable”.
- **Persistence and reliability.** Config schema v2 with in-place migration:
  v1 files load with safe defaults for new fields and save as v2. Writes are
  atomic (`tmp + fsync + rename`) with `.bak` rotation; a corrupt config falls
  back to `.bak`, then to defaults with a `.corrupt` copy. A boot guard counts
  unfinished starts and after three in a row enters safe mode (quarantines the
  config as `config.json.crash` and loads defaults with a toast). Abandoned
  `.tmp` cache files are cleaned on startup, cached icons/wallpaper thumbnails
  are automatically trimmed to 24 MiB/16 MiB (oldest first) and transient
  SteamGridDB previews are dropped at startup (user covers are never touched);
  icon caches are written atomically. Layout, sizes, favourites, theme, motion and workspace
  preferences, filter/sort, profile and covers survive restarts. Launch
  failures open an explanatory modal instead of hanging or changing the layout.
- **SteamGridDB worker.** Requests run on a dedicated libnx worker with
  immutable job state owned by the main thread, cooperative cancellation
  (Back closes/cancels an in-flight request; a new request supersedes the old
  one), unique preview temp files, one retry for transient network/5xx errors,
  stage/duration logging (`sgdb: stage=... ms=...`), localized error codes with
  a retry action, and JSON parsing via vendored `nlohmann::json` (2 MiB
  response cap, Unicode surrogate-pair safe, 24/96 item caps). The worker is
  always joined before shutdown/cleanup or a superseding request.

See [`docs/SPEC.md`](docs/SPEC.md) for the detailed product specification
(sections 8–17, in Russian).

## Controls

| Input | Desktop | Library | Settings |
| --- | --- | --- | --- |
| D-pad / left stick | card focus | grid cursor; Up from the first row focuses the toolbar | rows (Up/Down) / values (Left/Right) |
| A | launch game/Homebrew; widget → details; empty desktop → library | launch/action; on toolbar — search / sort / refresh | activate selected item |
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
  card (only free positions are valid); X opens the tile action menu for the
  card under the cursor or held (the menu includes Move to desktop… and
  Size…; Rename and SteamGridDB cover are in the Library); a short touch tap
  on any cell of a tile opens the same menu, while dragging moves the tile;
  Y toggles favourite; B cancels a held card, then exits edit mode; ZL exits
  edit mode.
- **Menus:** D-pad selects, A confirms, B closes; tapping outside closes the
  menu. **Confirmation dialogs:** Cancel is focused by default, so A cancels
  destructive actions; Left/Right moves focus between Confirm and Cancel, A
  activates the focused button, B cancels; buttons are tappable. Error and
  details dialogs close with A, B, X or a tap.
- **Desktop manager** (tap the desktop pill in the top bar or open it from
  Settings): D-pad moves tile focus, A opens a desktop or activates the “+”
  tile, X deletes (with confirmation), Y renames, + adds a desktop, L/R
  switches the active desktop, B closes. Focused tiles also expose touch
  Rename/Delete buttons.
- **Touch** works across cards, docks, toolbar, top-bar shortcuts, profile
  picker, menus, settings rows, desktop manager tiles and dialog buttons.
  In desktop edit mode a card can be dragged with a finger to a free cell and
  drops on release; outside edit mode a horizontal swipe across the desktop
  flips to the next/previous desktop on release (respecting “Wrap desktops”),
  while a vertical scrub is ignored; in the library grid a vertical swipe
  scrolls/advances the selection without activating the card (short taps still
  activate). Tiles slide in the swipe direction (normal and Reduced Motion
  SlideFade; instant with Animations off). On the lock screen a tap anywhere
  or any controller button (including HOME and extra buttons such as SL/SR)
  unlocks the passwordless mode; the unlock exit animation plays before
  desktop input is accepted. Menus and dialogs capture all input.

## Build

### GitHub Actions (recommended)

Every push to `main` builds `desknx.nro` and `desknx_qlaunch.nsp` in the
`devkitpro/devkita64:latest` container and uploads `desknx.nro` + `desknx.nacp`
as the `desknx-nro` artifact and `desknx_qlaunch.nsp` as the
`desknx-qlaunch-nsp` artifact (`Build NRO` workflow). Download them with:

```sh
gh run download -n desknx-nro
gh run download -n desknx-qlaunch-nsp
```

The workflow installs `switch-curl` from devkitPro pacman for SteamGridDB
artwork requests.

### Locally with devkitPro

Requirements: [devkitPro](https://devkitpro.org/wiki/Getting_Started) with
`switch-dev` (devkitA64, libnx, switch-tools), `switch-curl` and `switch-zlib`,
and `DEVKITPRO` pointing to the installation.

```sh
make -j"$(nproc)"              # desknx.nro (Homebrew launcher / hbmenu)
make -f Makefile.qlaunch -j"$(nproc)"  # desknx_qlaunch.nsp (HOME-menu package)
```

The first build produces `desknx.nro` in the project root. `NROFLAGS` in the
Makefile embeds `desknx.nacp`, the RomFS fonts (`romfs/`) and the application
icon (`assets/icon.jpg`); without these flags `elf2nro` would emit a bare
executable without fonts or metadata.

The second build compiles the same UI as a libnx `SystemApplet` (`-DDESKNX_QLAUNCH`,
`source/qlaunch/qlaunch_main.cpp`) with `source/qlaunch/desknx_qlaunch.json` as
NPDM and packs NSO + NPDM into `desknx_qlaunch.nsp` via the devkitPro
`elf2nso` / `npdmtool` / `build_pfs0` rules. The NSP has no embedded RomFS: the
installer copies the fonts to `sdmc:/switch/DeskNX/qlaunch/romfs/fonts/`.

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

### Replacing the Homebrew Menu (hbmenu)

DeskNX can be installed as the NRO that Atmosphère's title override loads in
place of hbmenu:

1. Copy `desknx.nro` to `sdmc:/switch/de/desknx.nro` and start DeskNX from
   hbmenu as usual.
2. Open **Tools → Меню и лаунчер / Menus & launcher**, choose **Install DeskNX
   as hbmenu** and confirm. The current `sdmc:/hbmenu.nro` is copied once to
   `sdmc:/hbmenu.nro.bak` (never overwritten by later updates); DeskNX then
   writes itself atomically to `sdmc:/hbmenu.nro`.
3. From now on, hold **R** while starting any installed game (title override)
   to open DeskNX as the Homebrew Menu with full access.
4. To update, copy the new NRO to `sdmc:/switch/de/desknx.nro` and open Tools →
   Меню и лаунчер — the screen offers **Update the hbmenu copy**. **Restore
   previous hbmenu** copies `hbmenu.nro.bak` back to `hbmenu.nro`; DeskNX
   itself stays in `switch/de/`.

The plain NRO can only replace the *Homebrew Menu*: it runs as a regular
homebrew/app process and cannot hold the system HOME-menu (qlaunch) session by
itself. Replacing qlaunch is done by the separate optional package below.

### Replacing the system HOME menu (qlaunch)

DeskNX can also run as the system HOME menu through Atmosphère's ExeFS override
for `0100000000001000` (`qlaunch`). This is a separate package; the NRO plays the
role of the Homebrew launcher (`hbmenu.nro`) while the NSP is the HOME menu.

1. Copy both `desknx.nro` and `desknx_qlaunch.nsp` to `sdmc:/switch/de/`.
2. Open DeskNX (from hbmenu or as hbmenu), go to **Settings → System → Меню и
   лаунчер** and choose **Install DeskNX as the HOME menu**. Read the warning and confirm
   (Cancel is focused by default).
   - `desknx_qlaunch.nsp` is copied to
     `sdmc:/atmosphere/contents/0100000000001000/exefs.nsp`; an existing foreign
     override folder is moved to `0100000000001000.desknx-backup` first.
   - `sdmc:/switch/DeskNX/qlaunch/romfs/fonts/` receives the bundled fonts;
     `sdmc:/switch/DeskNX/qlaunch/hbl-applet/` receives Atmosphère's hbloader
     extracted from `sdmc:/atmosphere/hbl.nsp` and patched for the applet pool.
   - `sdmc:/hbmenu.nro` becomes a copy of DeskNX (previous file kept once as
     `hbmenu.nro.bak`), used as the chain-loader for Homebrew.
3. Reboot the console. DeskNX now starts as the HOME menu: the desktop and
   library work as usual, games launch and resume in the background, HOME
   returns to DeskNX, and Sleep / Reboot / Shutdown are available in Power.
4. Homebrew NROs selected in the library launch through Atmosphère hbloader,
   which is served temporarily as the PhotoViewer applet while Homebrew runs;
   the override files under `atmosphere/contents/010000000000100D/exefs/` are
   removed when the applet exits, so the system Album is not replaced. Homebrew
   runs in **applet mode** (no full-RAM application mode yet).
5. To update, copy the new `desknx.nro` and `desknx_qlaunch.nsp` to
   `sdmc:/switch/de/`, open **Settings → System → Меню и лаунчер**, choose
   **Update the DeskNX HOME menu** and reboot.
6. **Return to the system launcher:** while running as the HOME menu, Power →
   **«Вернуться в системный лаунчер» / “Return to system launcher”** (also on
   the menu setup screen, Settings → About and the Network & DNS guide) disables
   DeskNX from qlaunch autostart — it removes our `exefs.nsp` and restores the
   previous HOME-menu override from `.desknx-backup` if present — and reboots
   into the system launcher. Settings, files and `hbmenu.nro` stay on the SD
   card, so DeskNX remains reachable as hbmenu; to restore DeskNX as the HOME
   menu, hold **R** while starting any installed game, then open Settings →
   System → Menus & launcher → Install DeskNX as the HOME menu and reboot.
7. **How to configure DNS / Wi-Fi:** DeskNX does not write network profiles
   and cannot open Internet Settings while it replaces qlaunch (SAMS `0x0b`
   only opens System Update). Settings → System → **Switch system settings
   (Wi-Fi, DNS)** (or the new **Network & DNS: how to set up** row, or the
   card in Switch functions) opens the **Network & DNS** guide with the current
   read-only DNS and step-by-step instructions. In HOME-menu mode choose
   **Return to system launcher** and confirm; after the reboot open **System
   Settings → Internet → Internet Settings → Registered Networks → your
   network → Change Settings → DNS Settings → Manual**, enter primary and
   secondary DNS (hold **B** to erase the zeros), Save and Connect/Test. For a
   wired connection use **Wired Connection → Change Settings → DNS Settings**
   with a compatible LAN adapter in the dock. DNS is stored per network and
   existing connections need a reconnect or reboot; if Wi-Fi is off, enable it
   or configure DNS in System Settings. Restore DeskNX as the HOME menu with
   the R-at-game-start path above. In applet/title-override mode the guide
   explains pressing HOME or closing DeskNX to reach the stock System Settings
   (SAMS `0x0b` from the System Update row is System Update only).

**Recovery with the console off:** remove or rename
`sdmc:/atmosphere/contents/0100000000001000` (the `.desknx-backup` folder, if
any, can be renamed back to `0100000000001000`). If a Homebrew launch was
interrupted and the Album opens hbloader, delete
`sdmc:/atmosphere/contents/010000000000100D/exefs` (and the now-empty
`010000000000100D` folder). Nothing else on the SD card is required for the
system launcher to boot.

**Honest limits and risks:** this is an Atmosphère override, not a Nintendo
signed HOME menu. Playing online with a modified HOME menu carries CFW/ban
risk. Homebrew runs in applet mode; system applets such as Album, controllers
and keyboard remain Nintendo's own applets. The 1.8.2 host build could stay on
a black screen after boot because it waited for a foreground message AM does
not send when qlaunch is already focused; 1.8.3 syncs the foreground gate from
`appletGetFocusState()` on startup/requests/poll (verified by code review and
host tests, still needs a real-console smoke test of game launch/resume,
Homebrew chain-load, sleep/wake, return to system launcher and the lock
screen). 1.8.4 adds the suspended-game launch confirmation, the desktop
“Close application” action and swipe desktop paging; the qlaunch close path
still needs the same real-console smoke test. 1.8.5 makes the stock Album,
Controllers, Mii editor and Profile applets in the qlaunch host asynchronous
(bounded 2 s create/start wait, HOME requests the applet to close); this path
still needs a real-console smoke test as well. 1.8.6 fixes background rendering
in the qlaunch host based on the 1.8.3 console log (previously DeskNX kept
rendering and logging `main: perf` while a game was in the foreground); this
still needs a real-console smoke test of 1.8.6: while a game is in the
foreground `main: perf` must not be logged, and it should resume after HOME.
The updater timeout/retry changes and the `desknx-live.log` FTP snapshot also
need console verification. 1.8.7 adds the user-journey menu/lock/library/glow
changes plus conservative qlaunch game-launch handoff fixes and diagnostics
(transition-buffer clear, RequestToDisplay approval, opaque launch screen and
0.18 s wait, applet/focus/handoff logs); these too must be smoke-tested on the
console, especially whether the black bars seen at game start disappear and
what the new log reports if they remain. 1.8.8 adds the tile slide/SlideFade
paging, lock-screen exit animation, wake coalescing/deferred refresh, HOME and
extra-button unlock, read-only DNS guide and Settings description/scrollbar
layout; these also require the 1.8.7/1.8.8 console checklist and nothing is
claimed as console-verified until the user reports back. 1.8.9 adds the
updater speed/diagnostics work and rolls back the 1.8.7 qlaunch transition
clear/manual display approval to the working default path with step logs; the
1.8.9 console checklist (including MGR-NX launch/resume) is still pending.

Runtime paths and notes:

- Config: `sdmc:/switch/DeskNX/config.json` (backup `config.json.bak`;
  quarantined damaged file `config.json.corrupt`).
- Log: `sdmc:/switch/DeskNX/desknx.log` (startup stages, libnx service
  results, config/font/scan/launch/profile events, applet calls, first-frame
  render stages and fatal-signal markers; every line is flushed immediately and
  also mirrored to stdout, so `nxlink -s` shows the same output live). At
  512 KB the previous log is kept as `sdmc:/switch/DeskNX/desknx-prev.log`.
- Live log for FTP: `sdmc:/switch/DeskNX/desknx-live.log` is a closed snapshot
  of the last 64 KiB of the current session (a line-aligned tail kept in
  memory), written at startup, about every 15 s when new lines arrived (also
  while the qlaunch host waits in the background) and on shutdown with a
  `=== <app> <version> live log snapshot (tail) ===` header.
  Because it is closed right after each write it can be downloaded over FTP
  while DeskNX (including the qlaunch host) is running; the main `desknx.log`
  stays append-only with 512 KB rotation and remains held open by the process.
- Metadata/icon caches: `sdmc:/switch/DeskNX/cache/`. Updater temporary files
  live in `sdmc:/switch/DeskNX/cache/update/` and are removed after install or
  cancel (stale `.tmp` files are cleaned at startup).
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

## Host preview harness and CI

The PC build runs the real `App` with a simulated `HostPlatform` and bundled
fixtures. It is for UI/logic iteration and never touches Switch services; all
library and system data in screenshots are synthetic.

```sh
# Builds the harness, runs self-test + every scenario with assertions,
# and fails on any check failure (use SANITIZE=1 for ASan/UBSan):
bash tools/run_host_tests.sh
```

The script lives in `tools/run_host_tests.sh`; CI runs the same script in two
jobs (`Host tests` and `Host ASan + UBSan`) alongside the devkitPro NRO build
and uploads `host-review-shots`. `selftest` covers config v1→v2 migration,
rejection/sanitisation, WCAG contrast for every theme/accent, image dimension
limits, SteamGridDB JSON fixtures (Unicode escapes, malformed, oversized,
caps), layout invariants, host config atomic backup, cache categories/clear,
library/config caps, Switch cache codec round-trips and malformed/unsafe
lines, NRO scanner fixtures/depth limit, qlaunch PFS0/NPDM patch contracts,
stock applet version/argument policy (`stockapplet.*`), diagnostics report and
boot-guard safe mode. Scenarios cover onboarding + game-first first run, rich desktop,
edit/move, launch states, library filters/search/drawer/actions,
settings/language/theme/UI-scale, confirmation dialogs, desktop manager,
theme review (Win98, SOCOMA, macOS, PSP, Switch, Vita), top-bar shortcuts,
profile picker/launch UID propagation, title-override notice,
Tools/Quick Settings/Add Widgets/Power/Diagnostics/Menus & launcher,
hbmenu install/restore/cancel/error (`menuspec`), HOME-menu
install/update/remove/error, host-mode Sleep/return-to-system-launcher
(`homespec`), GitHub update check/install/error/retry/cancel (`upspec`),
console serial ok/blanked/invalid in settings, Diagnostics and report
(`serialspec`), stock Switch function hub / SAMS results / host return
confirmation plus the read-only Network & DNS guide and both guide entry
points (`systemspec`), lock screen setup/password/wrong/mismatch/wake/
auto-sleep, all seven themed layouts, wake-burst fresh press, touchDown
arming, HOME/Extra button unlock and deferred wake refresh (`lockspec`),
desktop slide/SlideFade/off/backward transitions, lock-screen exit animation
normal/Reduced Motion/off and exit input blocking (`motionspec`), resume/dock
input safety (`lifecycle`), library caps (`stress`), Reduced Motion
persistence, top-bar focus, touch drag/swipe, cross-desktop drag (touch +
controller), desktop swipe paging and suspended-game launch confirmation /
close action (`deskspec`), wallpapers
(album PNG/JPG, persistence, touch, Win98 solid accent), custom fonts, honest
unknown sensors and corrupt-config recovery. `hostbuild/` is git-ignored. See `docs/TESTING.md` for details and
the device smoke-test checklist.

## Project layout

- `source/` — application, rendering, config/model and platform sources
  (`main.cpp`, `platform_switch.cpp`, `app*.cpp`, `render_*.cpp`,
  `profiles_ui.cpp`, `sgdb_ui.cpp`, `steamgriddb_client.cpp`, etc.)
- `source/theme.*` — themes, wallpapers, palettes and chrome style flags
- `source/resource_limits.h` - bounded library/config budgets shared by app, sanitizer and tests
- `source/switch_cache_codec.h` - pure Switch cache TSV codecs (contract-tested on host)
- `source/qlaunch_assets.h` - pure PFS0/NSP parser and hbloader NPDM applet patch (contract-tested on host)
- `source/stock_applet_args.h` - pure constexpr libnx stock-applet version/argument policy (host-tested as `stockapplet.*`)
- `source/log_ring.h` - pure line-aligned 64 KiB live-log tail buffer and snapshot timer (host-tested as `logring.*`)
- `source/update_retry.h` - pure transient curl/HTTP retry policy for the GitHub updater (host-tested as `updateretry.*`)
- `source/qlaunch/qlaunch_main.cpp`, `source/qlaunch/desknx_qlaunch.json` - libnx SystemApplet entry point and NPDM for the optional HOME-menu package
- `Makefile.qlaunch` - builds `desknx_qlaunch.nsp` (NSO + NPDM packed with `build_pfs0`)
- `source/update_util.{h,cpp}` - pure GitHub updater helpers (semver, release JSON, URL allowlist, NRO/NSP validation, SHA-256; host-tested)
- `source/github_updater.{h,cpp}` - libcurl HTTPS client for GitHub release checks and asset downloads
- `source/update_ui.cpp` - updater overlay and settings status text
- `source/serial_check.h` - console serial (PRODINFO/cal0) blanking classification
- `source/lock_check.h` - pure lock-screen D-pad gesture hashing/verification helpers
- `source/lock_ui.cpp` - themed lock screen rendering and lock input/password setup
- `source/ui_layout.h` — shared layout rects: top bar, dock, library grid
  (4 columns), details drawer, settings panels; draw and hit-test code read the
  same values instead of duplicating coordinates
- `include/desknx/` — adapted Transwitch helpers (`NroScanner.hpp`,
  `SteamGridDbClient.hpp`), pure SteamGridDB JSON parsing header
  (`SteamGridDbParse.hpp`)
- `tools/run_host_tests.sh` — host build + self-test/scenario assertions
  (used locally and by CI; `SANITIZE=1` enables ASan/UBSan)
- `romfs/fonts/` — bundled Inter font files and licence
- `assets/icon.jpg` — application icon embedded in the NRO
- `tools/` — host preview harness and simulated platform
- `vendor/` — `stb_image.h`, `stb_truetype.h`, `nlohmann/json.hpp`
- `docs/SPEC.md` — product/logic specification (RU)
- `docs/PLAN.md` — development roadmap and verification notes (RU)
- `docs/MASTER_PLAN.md` — overall quality plan and backend assessment (RU)
- `docs/REFORM_PROMPT.md` — consolidated stabilization/redesign brief (RU)
- `docs/ARCHITECTURE.md`, `docs/TESTING.md`, `docs/THEMES.md` — architecture,
  testing/device checklist and honest theme adaptation matrix
- `.github/workflows/build.yml` — CI: host tests, ASan/UBSan, NRO build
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

- Real-device verification so far covers the 1.1.0 core and the 1.4.1 log;
  newer releases up to 1.8.5 were exercised by the host harness/CI and
  cross-compiled for Switch; 1.8.6 added the qlaunch render-gate, updater
  timeout and live-log changes; 1.8.7 added the user-journey UI/lock/menu
  changes and originally added qlaunch transition-buffer clearing and manual
  RequestToDisplay approval; 1.8.8 added tile slide/SlideFade, lock-exit,
  wake and DNS-guide changes; 1.8.9 adds the updater speed/diagnostics work
  and rolls back the 1.8.7 transition-buffer clear/manual display approval
  after a hard black screen when launching MGR-NX from the 1.8.8 HOME menu
  (default auto-approval path plus step logs remain). All of these still need
  a console smoke test (crossfade timing, 60 fps responsiveness, SteamGridDB
  cancel/supersede and shutdown during a request, cache clear, safe mode,
  onboarding, HOME-menu host game launch/resume with MGR-NX first, Homebrew
  chain-load, sleep/wake and return to system launcher). The black bars seen
  at game launch in 1.8.3/1.8.6 still need confirmation on 1.8.9; the user
  must report whether they disappear and send the updated log if they remain
  or if any launch hangs.
- Themes are honest adaptations, not 1:1 UI clones: Win98 is an intentional
  98/XP-style hybrid with requested rounded title plates, SOCOMA is an
  Apple-dark styling, macOS/PSP Wave/Switch/Vita use DeskNX's own 6×3 grid
  rather than the original OS/console layouts (see `docs/THEMES.md`).
- The `.nro` build can replace only the Homebrew Menu (`hbmenu.nro`) via title
  override; after launching a game it exits to HOS like hbmenu. Replacing the
  system HOME menu (`qlaunch`) is done by the optional `desknx_qlaunch.nsp`
  package installed as an Atmosphère ExeFS override (with explicit recovery
  and CFW/ban-risk warnings). Inside that host mode Homebrew still runs in
  applet mode (hbloader served as the PhotoViewer applet), and the host is
  pending real-console smoke testing.
- In title-override (Application) mode retail HOS does not let a launcher
  choose the account; profile selection only takes effect in Album applet mode
  (HOS 11.0+, SAMS `0x20`) or on environments that accept the debug
  user-launch API. Homebrew chain-loading requires a loader that implements
  next-load (hbmenu).
- Picking the system Album or controller applet is delegated to Nintendo's
  applets; if the current applet mode/state does not allow opening them, DeskNX
  reports that instead of pretending they opened.
- **GitHub updates require network access** to `api.github.com` and
  `github.com`/GitHub release CDN, and only official release assets named
  `desknx.nro` and `desknx_qlaunch.nsp` are accepted. The updater verifies
  HTTPS, the repository release URL, size limits, file structure and the
  release asset's SHA-256 digest (when GitHub returns one); it never downloads
  from arbitrary links. Updated files apply after relaunching DeskNX (NRO
  mode) or rebooting (HOME-menu host mode). In HOME-menu host mode the GitHub
  API request works through the system network stack; very old firmware/curl
  versions may lack TLS 1.2 support for GitHub.
- **Serial-number check** reports what `setsysGetSerialNumber` (PRODINFO/cal0)
  exposes: normal serials are masked (`XAW…452`), blanked PRODINFO
  (`XAW00000000000`, all-zeroes or empty) is flagged, and malformed/check-digit
  failures are marked invalid. It is a read-only status check; it never writes
  or deletes PRODINFO/cal0 and cannot restore a wiped serial. Runtime hiding of
  the serial is configured in the CFW (`exosphere.ini`
  `blank_prodinfo_emummc`/`blank_prodinfo_sysmmc`, or hekate's `cal0blank`,
  which overrides `exosphere.ini` when present).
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
