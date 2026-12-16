# DeskNX

A homebrew desktop and launcher for Nintendo Switch (NRO).

## Status

Project bootstrap: build pipeline and minimal libnx skeleton are in place.
Product features are under active development.

## Build

### GitHub Actions (recommended)

Every push to `main` builds `desknx.nro` in the `devkitpro/devkita64` container.
The resulting `desknx.nro` and `desknx.nacp` are attached to the workflow run
as the `desknx-nro` artifact.

### Locally with devkitPro

Requirements:

- [devkitPro](https://devkitpro.org/wiki/Getting_Started) with `switch-dev`
  (devkitA64, libnx, switch-tools)
- `DEVKITPRO` pointing to the devkitPro installation

```sh
make -j"$(nproc)"
```

The build produces `desknx.nro` in the project root.

> On Windows + MSYS2, GNU make has trouble with spaces in the project path.
> If the checkout path contains spaces, map a drive letter first:
> `subst X: "C:\path\to\SWIDESKNX"` and build from `X:\` (or use CI).

## Run on a Switch

1. Launch hbmenu on the console and enable network access.
2. Find the console IP in System Settings or hbmenu.
3. From this directory run:

```sh
nxlink -s -a <switch-ip> desknx.nro
```

The `-s` flag keeps stdout attached to the console. Press `+` in the app to exit.

## Layout

- `source/` — application sources (`main.c` is the entry point)
- `include/` — headers
- `data/` — binary assets compiled into the application
- `romfs/` — files packaged into RomFS
- `.github/workflows/build.yml` — CI that builds and uploads the NRO
