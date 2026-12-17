#pragma once

#include <cstddef>

// Bounded resource budgets shared by the app, config sanitizer and host tests.
// The console launcher must degrade gracefully instead of growing without
// limit when the SD card contains a pathological library or config.
namespace desknx::limits {

constexpr size_t MaxGames = 512;      // installed titles discovered per scan
constexpr size_t MaxHomebrew = 256;   // .nro files discovered per scan
constexpr size_t MaxWidgets = 6;      // fixed widget catalog
constexpr size_t MaxLibraryItems = MaxGames + MaxHomebrew + MaxWidgets;

// Per-item state map in config.json (favorites, custom titles, covers, ...).
constexpr size_t MaxItemStates = 1024;

// Config file read/save guard (matches the existing 4 MiB parse limit).
constexpr size_t MaxConfigBytes = 4u * 1024u * 1024u;

} // namespace desknx::limits
