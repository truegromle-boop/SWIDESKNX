# DeskNX

Nintendo Switch homebrew application built as an NRO.

## Requirements

- [devkitPro](https://devkitpro.org/wiki/Getting_Started) with devkitA64, libnx and tools
- DEVKITPRO environment variable (or the default install path)

## Build

~~~sh
make
~~~

The build produces desknx.nro.

## Run on a Switch

1. Launch hbmenu on the console and enable network access.
2. Find the console IP in System Settings or hbmenu.
3. From this directory run:

~~~sh
nxlink -s -a <switch-ip> desknx.nro
~~~

The -s flag keeps stdout attached to the console. Press + in the app to exit.

## Layout

- source/main.c - application entry point
- include/ - headers
- data/ - binary assets compiled into the application
- romfs/ - files packaged into RomFS
