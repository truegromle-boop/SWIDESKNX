#pragma once

#include "gfx.h"

enum class Icon {
    Home,
    Library,
    Layers,
    Settings,
    Clock,
    Battery,
    Wifi,
    Bluetooth,
    Gamepad,
    Star,
    StarFilled,
    Search,
    Plus,
    Refresh,
    ChevronLeft,
    ChevronRight,
    ChevronDown,
    Play,
    Check,
    Trash,
    Move,
    Resize,
    Info,
    Edit,
    Sparkles,
    Memory,
    Storage,
    Warning,
    Close,
    Back,
    Keyboard,
    Folder,
    More,
    Moon,
};

// Draws a vector icon at (cx, cy), fitting into a size x size box. Coordinates are anti-aliased.
void drawIcon(Canvas &c, Icon icon, float cx, float cy, float size, RGBA color);
