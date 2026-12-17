#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

// Grid is fixed at 6 x 3 cells, up to 12 desktops.
constexpr int kGridCols = 6;
constexpr int kGridRows = 3;
constexpr int kMaxDesktops = 12;

enum class Lang : int { Ru = 0, En = 1 };

enum class ObjType : uint8_t { Game = 0, Homebrew = 1, Widget = 2 };

enum class WidgetKind : uint8_t {
    Clock = 0,
    Battery,
    Memory,
    Storage,
    Network,
    Controllers,
    Count
};

struct Size {
    int w = 1;
    int h = 1;
};

// Allowed card footprints, in the order shown in the UI.
constexpr Size kAllowedSizes[6] = {{1, 1}, {2, 1}, {3, 1}, {2, 2}, {3, 2}, {2, 3}};

bool isAllowedSize(int w, int h);
int sizeIndex(int w, int h);
bool fitsInGrid(int col, int row, int w, int h);

std::string sanitizeUtf8(const std::string &in, size_t maxCodepoints = 96, bool singleLine = true);
std::string lowerAsciiRu(const std::string &s);
bool startsWith(const std::string &s, const std::string &prefix);
bool endsWithNoCase(const std::string &s, const std::string &suffix);
bool parseIntStrict(const std::string &s, int &out);
std::string trimCopy(const std::string &s);
std::string formatBytes(uint64_t bytes);
std::string hex16(uint64_t v);

// Persistent per-item metadata (favorites, custom title, last launch, cover style).
struct ItemState {
    bool favorite = false;
    std::string customTitle;
    uint64_t lastPlayed = 0;
    std::string cover = "auto"; // auto | accent | dark | light
};

// A card placed on a desktop. Position is the top-left cell.
struct Card {
    std::string itemId;
    int col = 0;
    int row = 0;
    int w = 1;
    int h = 1;
    std::string snapshotTitle;
    ObjType snapshotType = ObjType::Game;
};

struct Desktop {
    std::string name;
    std::string wallpaper = "aurora";
    std::vector<Card> cards;
};

struct Config {
    int version = 1;
    std::string theme = "aurora";
    std::string accent = "auto";
    std::string font = "builtin"; // builtin (Inter) or a TTF file name from DeskNX/fonts
    std::string language = "ru";
    bool animations = true;
    bool reduceMotion = false;
    bool wallpaperEffects = true; // decorative wallpaper glows/ribbons
    bool clock24 = true;
    int uiScale = 0;              // 0 = normal, 1 = large (TV readability)
    bool libraryDetails = false;  // library side drawer (collapsed by default)
    int activeDesktop = 0;
    std::string sort = "name";   // name | recent | size
    std::string filter = "all";  // all | game | homebrew | widget | favorites | recent
    // Workspace behaviour preferences.
    bool desktopWrap = true;
    bool contextAnchored = true;
    bool showKeyHints = true;
    std::string steamGridDbKey;  // SteamGridDB API key for cover artwork
    std::string selectedProfileUid; // chosen console profile (32 hex chars) for game launches
    // Lock screen: optional 4..8 press D-pad password stored salted/hashed.
    bool lockScreen = false;
    std::string lockSalt;
    std::string lockHash;
    int lockLength = 0;
    bool firstRun = true;
    std::map<std::string, ItemState> items;
    std::vector<Desktop> desktops;
};

Config defaultConfig(Lang lang);
bool parseConfig(const std::string &text, Config &out, std::string &error);
std::string serializeConfig(const Config &cfg);
// Clamps values, drops invalid cards/desktops/oversized item-state overflow
// and repairs the active desktop. Returns the number of dropped records.
int sanitizeConfig(Config &cfg);

const char *typeKey(ObjType t);
bool typeFromKey(const std::string &key, ObjType &out);
const char *widgetKey(WidgetKind k);
bool widgetFromKey(const std::string &key, WidgetKind &out);
std::string widgetItemId(WidgetKind k);
ObjType typeFromItemId(const std::string &id);

bool isValidItemId(const std::string &id);
bool isValidHomebrewPath(const std::string &path);
bool isValidCoverStyle(const std::string &style);

bool cardFits(const Desktop &d, int col, int row, int w, int h, int ignoreCard = -1);
bool findFirstFit(const Desktop &d, int w, int h, int &col, int &row);
int findCardIndex(const Desktop &d, const std::string &itemId);

// Adds a card with a free-space search. Returns false when it does not fit.
bool placeCard(Desktop &d, const std::string &itemId, ObjType type, const std::string &title, int w, int h,
               int col = -1, int row = -1);

bool itemOnAnyDesktop(const Config &cfg, const std::string &itemId);
void cleanupItemState(Config &cfg);
