#include "model.h"
#include "resource_limits.h"
#include "lock_check.h"

#define JSON_NOEXCEPTION
#include "../vendor/json.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using json = nlohmann::json;

// ---------------------------------------------------------------------------
// Small utilities
// ---------------------------------------------------------------------------

bool startsWith(const std::string &s, const std::string &prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

bool endsWithNoCase(const std::string &s, const std::string &suffix) {
    if (s.size() < suffix.size()) return false;
    size_t off = s.size() - suffix.size();
    for (size_t i = 0; i < suffix.size(); ++i) {
        char a = s[off + i], b = suffix[i];
        if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
        if (a != b) return false;
    }
    return true;
}

std::string trimCopy(const std::string &s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

bool parseIntStrict(const std::string &s, int &out) {
    if (s.empty() || s.size() > 9) return false;
    int v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        v = v * 10 + (c - '0');
    }
    out = v;
    return true;
}

std::string hex16(uint64_t v) {
    static const char *digits = "0123456789abcdef";
    std::string s(16, '0');
    for (int i = 15; i >= 0; --i) {
        s[static_cast<size_t>(i)] = digits[v & 0xF];
        v >>= 4;
    }
    return s;
}

std::string formatBytes(uint64_t bytes) {
    static const char *units[] = {"B", "KB", "MB", "GB", "TB"};
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        ++unit;
    }
    char buf[48];
    if (unit == 0) {
        std::snprintf(buf, sizeof(buf), "%llu %s", static_cast<unsigned long long>(bytes), units[unit]);
    } else if (value >= 100.0) {
        std::snprintf(buf, sizeof(buf), "%.0f %s", value, units[unit]);
    } else {
        std::snprintf(buf, sizeof(buf), "%.1f %s", value, units[unit]);
    }
    return buf;
}

// Strict UTF-8 iteration; invalid bytes become U+FFFD.
static uint32_t decodeOne(const std::string &s, size_t &i) {
    unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) {
        ++i;
        return c;
    }
    auto cont = [&](size_t k) -> bool {
        return i + k < s.size() && (static_cast<unsigned char>(s[i + k]) & 0xC0) == 0x80;
    };
    uint32_t cp = 0xFFFD;
    size_t len = 1;
    if ((c & 0xE0) == 0xC0 && cont(1)) {
        cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3F);
        len = 2;
        if (cp < 0x80) cp = 0xFFFD;
    } else if ((c & 0xF0) == 0xE0 && cont(1) && cont(2)) {
        cp = ((c & 0x0F) << 12) | ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 6) |
             (static_cast<unsigned char>(s[i + 2]) & 0x3F);
        len = 3;
        if (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
    } else if ((c & 0xF8) == 0xF0 && cont(1) && cont(2) && cont(3)) {
        cp = ((c & 0x07) << 18) | ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 12) |
             ((static_cast<unsigned char>(s[i + 2]) & 0x3F) << 6) | (static_cast<unsigned char>(s[i + 3]) & 0x3F);
        len = 4;
        if (cp < 0x10000 || cp > 0x10FFFF) cp = 0xFFFD;
    }
    i += len;
    return cp;
}

static void appendUtf8(std::string &out, uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

std::string sanitizeUtf8(const std::string &in, size_t maxCodepoints, bool singleLine) {
    std::string out;
    out.reserve(std::min<size_t>(in.size(), maxCodepoints * 4));
    size_t i = 0, count = 0;
    bool lastWasSpace = false;
    while (i < in.size() && count < maxCodepoints) {
        uint32_t cp = decodeOne(in, i);
        if (cp < 0x20 || cp == 0x7F) {
            if (!singleLine) continue;
            cp = ' ';
        }
        if (cp == 0x2028 || cp == 0x2029) cp = ' ';
        if (singleLine && cp == ' ') {
            if (lastWasSpace) continue;
            lastWasSpace = true;
        } else {
            lastWasSpace = false;
        }
        appendUtf8(out, cp);
        ++count;
    }
    if (singleLine) {
        while (!out.empty() && out.back() == ' ') out.pop_back();
        size_t lead = 0;
        while (lead < out.size() && out[lead] == ' ') ++lead;
        if (lead) out.erase(0, lead);
    }
    return out;
}

std::string lowerAsciiRu(const std::string &s) {
    std::string out;
    out.reserve(s.size());
    size_t i = 0;
    while (i < s.size()) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c >= 'A' && c <= 'Z') {
            out.push_back(static_cast<char>(c - 'A' + 'a'));
            ++i;
        } else if (c == 0xD0 && i + 1 < s.size()) {
            unsigned char n = static_cast<unsigned char>(s[i + 1]);
            if (n >= 0x90 && n <= 0xAF) { // А-Я -> а-я
                out.push_back(static_cast<char>(0xD0));
                out.push_back(static_cast<char>(n + 0x20));
                i += 2;
            } else if (n == 0x81) { // Ё -> ё
                out.push_back(static_cast<char>(0xD1));
                out.push_back(static_cast<char>(0x91));
                i += 2;
            } else {
                out.push_back(static_cast<char>(c));
                ++i;
            }
        } else if (c == 0xD0 || (c >= 0xD1 && c <= 0xD3)) {
            // Already lowercase Cyrillic or other scripts: copy verbatim.
            out.push_back(static_cast<char>(c));
            if (i + 1 < s.size()) {
                out.push_back(s[i + 1]);
                i += 2;
            } else {
                ++i;
            }
        } else {
            out.push_back(static_cast<char>(c));
            ++i;
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// Sizes / id helpers
// ---------------------------------------------------------------------------

bool isAllowedSize(int w, int h) {
    for (const auto &s : kAllowedSizes) {
        if (s.w == w && s.h == h) return true;
    }
    return false;
}

int sizeIndex(int w, int h) {
    for (int i = 0; i < 6; ++i) {
        if (kAllowedSizes[i].w == w && kAllowedSizes[i].h == h) return i;
    }
    return -1;
}

bool fitsInGrid(int col, int row, int w, int h) {
    return col >= 0 && row >= 0 && w > 0 && h > 0 && col + w <= kGridCols && row + h <= kGridRows;
}

const char *typeKey(ObjType t) {
    switch (t) {
    case ObjType::Game: return "game";
    case ObjType::Homebrew: return "homebrew";
    case ObjType::Widget: return "widget";
    }
    return "game";
}

bool typeFromKey(const std::string &key, ObjType &out) {
    if (key == "game") { out = ObjType::Game; return true; }
    if (key == "homebrew") { out = ObjType::Homebrew; return true; }
    if (key == "widget") { out = ObjType::Widget; return true; }
    return false;
}

static const char *kWidgetKeys[] = {"clock", "battery", "memory", "storage", "network", "controllers"};

const char *widgetKey(WidgetKind k) {
    int i = static_cast<int>(k);
    if (i < 0 || i >= static_cast<int>(WidgetKind::Count)) return "clock";
    return kWidgetKeys[i];
}

bool widgetFromKey(const std::string &key, WidgetKind &out) {
    for (int i = 0; i < static_cast<int>(WidgetKind::Count); ++i) {
        if (key == kWidgetKeys[i]) {
            out = static_cast<WidgetKind>(i);
            return true;
        }
    }
    return false;
}

std::string widgetItemId(WidgetKind k) {
    return std::string("widget:") + widgetKey(k);
}

static bool isHex16(const std::string &s) {
    if (s.size() != 16) return false;
    for (char c : s) {
        bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!ok) return false;
    }
    return true;
}

bool isValidHomebrewPath(const std::string &path) {
    if (!startsWith(path, "sdmc:/switch/")) return false;
    if (path.size() > 500 || !endsWithNoCase(path, ".nro")) return false;
    std::string tail = path.substr(std::strlen("sdmc:/switch/"));
    if (tail.empty() || tail[0] == '/') return false;
    size_t segLen = 0;
    for (size_t i = 0; i < tail.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(tail[i]);
        if (c < 0x20 || c == 0x7F || c == '\\') return false;
        if (c == '/') {
            if (segLen == 0) return false;
            segLen = 0;
        } else {
            if (segLen >= 2 && tail[i - 1] == '.' && tail[i - 2] == '.') return false;
            ++segLen;
        }
    }
    // Reject any path component equal to "..".
    size_t pos = 0;
    while (pos <= tail.size()) {
        size_t slash = tail.find('/', pos);
        if (slash == std::string::npos) slash = tail.size();
        if (slash - pos == 2 && tail[pos] == '.' && tail[pos + 1] == '.') return false;
        pos = slash + 1;
    }
    return true;
}

bool isValidItemId(const std::string &id) {
    if (id.empty() || id.size() > 600) return false;
    if (startsWith(id, "game:")) return isHex16(id.substr(5));
    if (startsWith(id, "hb:")) return isValidHomebrewPath(id.substr(3));
    if (startsWith(id, "widget:")) {
        WidgetKind k;
        return widgetFromKey(id.substr(7), k);
    }
    return false;
}

ObjType typeFromItemId(const std::string &id) {
    if (startsWith(id, "widget:")) return ObjType::Widget;
    if (startsWith(id, "hb:")) return ObjType::Homebrew;
    return ObjType::Game;
}

bool isValidCoverStyle(const std::string &style) {
    return style == "auto" || style == "accent" || style == "dark" || style == "light";
}

// ---------------------------------------------------------------------------
// Config defaults / sanitize
// ---------------------------------------------------------------------------

static std::string defaultDesktopName(Lang lang, int index) {
    if (lang == Lang::Ru) {
        if (index == 0) return "Главная";
        return "Стол " + std::to_string(index + 1);
    }
    if (index == 0) return "Home";
    return "Desktop " + std::to_string(index + 1);
}

Config defaultConfig(Lang lang) {
    Config c;
    c.version = 2;
    c.language = lang == Lang::Ru ? "ru" : "en";
    c.theme = "aurora";
    c.accent = "auto";
    c.animations = true;
    c.reduceMotion = false;
    c.wallpaperEffects = true;
    c.clock24 = true;
    c.activeDesktop = 0;
    c.desktopWrap = true;
    c.contextAnchored = true;
    c.showKeyHints = true;
    c.sort = "name";
    c.filter = "all";
    c.firstRun = true;
    Desktop d;
    d.name = defaultDesktopName(lang, 0);
    d.wallpaper = "aurora";
    c.desktops.push_back(d);
    return c;
}

static bool knownTheme(const std::string &s) {
    return s == "aurora" || s == "sunset" || s == "mint" || s == "mono" || s == "socoma" || s == "win98" ||
           s == "macos" || s == "psp" || s == "switch" || s == "vita";
}
static bool knownAccent(const std::string &s) {
    return s == "auto" || s == "mint" || s == "sky" || s == "lavender" || s == "coral" || s == "amber" ||
           s == "rose";
}
static bool knownWallpaper(const std::string &s) {
    if (s.rfind("album:", 0) == 0) return s.size() > 8 && s.size() < 512;
    return s == "aurora" || s == "dusk" || s == "ocean" || s == "ember" || s == "forest" || s == "mono" ||
           s == "socoma" || s == "win98" || s == "macos" || s == "psp" || s == "winclouds" || s == "winteal" ||
           s == "switch" || s == "vita";
}

static std::string getStr(const json &j, const char *key, const std::string &def) {
    if (!j.is_object()) return def;
    auto it = j.find(key);
    if (it == j.end() || !it->is_string()) return def;
    return it->get<std::string>();
}

static bool getBool(const json &j, const char *key, bool def) {
    if (!j.is_object()) return def;
    auto it = j.find(key);
    if (it == j.end() || !it->is_boolean()) return def;
    return it->get<bool>();
}

static int getInt(const json &j, const char *key, int def) {
    if (!j.is_object()) return def;
    auto it = j.find(key);
    if (it == j.end() || !it->is_number_integer()) return def;
    int64_t v = it->get<int64_t>();
    if (v < -1000000 || v > 1000000) return def;
    return static_cast<int>(v);
}

static uint64_t getU64(const json &j, const char *key, uint64_t def) {
    if (!j.is_object()) return def;
    auto it = j.find(key);
    if (it == j.end()) return def;
    if (it->is_number_unsigned()) return it->get<uint64_t>();
    if (it->is_number_integer()) {
        int64_t v = it->get<int64_t>();
        return v >= 0 ? static_cast<uint64_t>(v) : def;
    }
    return def;
}

int sanitizeConfig(Config &cfg) {
    int dropped = 0;
    if (!knownTheme(cfg.theme)) cfg.theme = "aurora";
    if (!knownAccent(cfg.accent)) cfg.accent = "auto";
    if (cfg.language != "ru" && cfg.language != "en") cfg.language = "ru";
    if (cfg.steamGridDbKey.size() > 128) cfg.steamGridDbKey.resize(128);
    {
        std::string cleaned;
        cleaned.reserve(cfg.steamGridDbKey.size());
        for (unsigned char ch : cfg.steamGridDbKey) {
            if (ch >= 33 && ch <= 126) cleaned.push_back(static_cast<char>(ch));
        }
        cfg.steamGridDbKey = std::move(cleaned);
    }
    {
        std::string cleaned;
        for (char ch : cfg.selectedProfileUid) {
            if ((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F')) {
                cleaned.push_back(static_cast<char>(ch >= 'A' && ch <= 'F' ? ch - 'A' + 'a' : ch));
            }
        }
        cfg.selectedProfileUid = cleaned.size() == 32 ? cleaned : std::string();
    }
    if (cfg.sort != "name" && cfg.sort != "recent" && cfg.sort != "size") cfg.sort = "name";
    if (cfg.filter != "all" && cfg.filter != "game" && cfg.filter != "homebrew" && cfg.filter != "widget" &&
        cfg.filter != "favorites" && cfg.filter != "recent")
        cfg.filter = "all";
    // Lock-screen credentials: keep only a structurally valid salt/hash/length,
    // otherwise drop the password instead of locking the user out.
    cfg.lockSalt = desknx::lock::lowerHex(cfg.lockSalt);
    cfg.lockHash = desknx::lock::lowerHex(cfg.lockHash);
    if (!desknx::lock::credentialValid(cfg.lockSalt, cfg.lockHash, static_cast<size_t>(std::max(0, cfg.lockLength)))) {
        cfg.lockSalt.clear();
        cfg.lockHash.clear();
        cfg.lockLength = 0;
    }
    Lang lang = cfg.language == "ru" ? Lang::Ru : Lang::En;
    cfg.uiScale = std::clamp(cfg.uiScale, 0, 1);
    cfg.version = 2;

    if (cfg.desktops.empty()) {
        Desktop d;
        d.name = defaultDesktopName(lang, 0);
        d.wallpaper = "aurora";
        cfg.desktops.push_back(d);
    }
    if (static_cast<int>(cfg.desktops.size()) > kMaxDesktops) {
        dropped += static_cast<int>(cfg.desktops.size()) - kMaxDesktops;
        cfg.desktops.resize(kMaxDesktops);
    }
    for (size_t di = 0; di < cfg.desktops.size(); ++di) {
        Desktop &d = cfg.desktops[di];
        d.name = sanitizeUtf8(d.name, 28, true);
        if (d.name.empty()) d.name = defaultDesktopName(lang, static_cast<int>(di));
        if (!knownWallpaper(d.wallpaper)) d.wallpaper = "aurora";

        std::vector<Card> kept;
        kept.reserve(d.cards.size());
        for (Card &c : d.cards) {
            if (!isValidItemId(c.itemId) || !isAllowedSize(c.w, c.h) || !fitsInGrid(c.col, c.row, c.w, c.h)) {
                ++dropped;
                continue;
            }
            bool dup = false;
            for (const Card &k : kept) {
                if (k.itemId == c.itemId) { dup = true; break; }
            }
            if (dup) { ++dropped; continue; }
            kept.push_back(c);
        }
        // Overlap pass (kept cards may still overlap each other).
        std::vector<Card> clean;
        clean.reserve(kept.size());
        for (Card &c : kept) {
            bool overlap = false;
            for (const Card &k : clean) {
                if (c.col < k.col + k.w && c.col + c.w > k.col && c.row < k.row + k.h && c.row + c.h > k.row) {
                    overlap = true;
                    break;
                }
            }
            if (overlap) { ++dropped; continue; }
            c.snapshotTitle = sanitizeUtf8(c.snapshotTitle, 80, true);
            if (c.snapshotTitle.empty()) c.snapshotTitle = c.itemId;
            c.snapshotType = typeFromItemId(c.itemId);
            clean.push_back(std::move(c));
        }
        d.cards = std::move(clean);
    }
    if (cfg.activeDesktop < 0) cfg.activeDesktop = 0;
    if (cfg.activeDesktop >= static_cast<int>(cfg.desktops.size()))
        cfg.activeDesktop = static_cast<int>(cfg.desktops.size()) - 1;

    std::map<std::string, ItemState> items;
    for (auto &kv : cfg.items) {
        if (!isValidItemId(kv.first)) continue;
        if (items.size() >= desknx::limits::MaxItemStates) {
            ++dropped;
            continue;
        }
        ItemState st = kv.second;
        st.customTitle = sanitizeUtf8(st.customTitle, 80, true);
        if (!isValidCoverStyle(st.cover)) st.cover = "auto";
        items[kv.first] = std::move(st);
    }
    cfg.items = std::move(items);
    cleanupItemState(cfg);
    return dropped;
}

bool parseConfig(const std::string &text, Config &out, std::string &error) {
    error.clear();
    if (text.empty()) { error = "empty"; return false; }
    if (text.size() > desknx::limits::MaxConfigBytes) { error = "too_large"; return false; }
    json j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        error = "invalid_json";
        return false;
    }
    Config c;
    // v1 files are migrated in-place: unknown fields keep safe defaults and the
    // next save writes schema version 2.
    c.version = 2;
    c.theme = getStr(j, "theme", "aurora");
    c.accent = getStr(j, "accent", "auto");
    c.font = sanitizeUtf8(getStr(j, "font", "builtin"), 64, true);
    if (c.font.empty()) c.font = "builtin";
    c.language = getStr(j, "language", "ru");
    c.animations = getBool(j, "animations", true);
    c.reduceMotion = getBool(j, "reduceMotion", false);
    c.wallpaperEffects = getBool(j, "wallpaperEffects", true);
    c.clock24 = getBool(j, "clock24", true);
    c.uiScale = getInt(j, "uiScale", 0);
    c.libraryDetails = getBool(j, "libraryDetails", false);
    c.activeDesktop = getInt(j, "activeDesktop", 0);
    c.desktopWrap = getBool(j, "desktopWrap", true);
    c.contextAnchored = getBool(j, "contextAnchored", true);
    c.showKeyHints = getBool(j, "showKeyHints", true);
    c.sort = getStr(j, "sort", "name");
    c.filter = getStr(j, "filter", "all");
    c.steamGridDbKey = getStr(j, "steamGridDbKey", "");
    c.selectedProfileUid = getStr(j, "selectedProfileUid", "");
    c.lockScreen = getBool(j, "lockScreen", false);
    c.lockSalt = getStr(j, "lockSalt", "");
    c.lockHash = getStr(j, "lockHash", "");
    c.lockLength = getInt(j, "lockLength", 0);
    bool hasDesktopsKey = false;
    if (j.contains("desktops") && j["desktops"].is_array()) hasDesktopsKey = true;
    c.firstRun = getBool(j, "firstRun", !hasDesktopsKey);

    if (j.contains("items") && j["items"].is_object()) {
        for (auto it = j["items"].begin(); it != j["items"].end(); ++it) {
            if (!it.value().is_object()) continue;
            ItemState st;
            st.favorite = getBool(it.value(), "favorite", false);
            st.customTitle = getStr(it.value(), "customTitle", "");
            st.lastPlayed = getU64(it.value(), "lastPlayed", 0);
            st.cover = getStr(it.value(), "cover", "auto");
            c.items[it.key()] = std::move(st);
        }
    }

    if (hasDesktopsKey) {
        const json &arr = j["desktops"];
        for (const json &jd : arr) {
            if (!jd.is_object()) continue;
            Desktop d;
            d.name = getStr(jd, "name", "");
            d.wallpaper = getStr(jd, "wallpaper", "aurora");
            if (jd.contains("cards") && jd["cards"].is_array()) {
                for (const json &jc : jd["cards"]) {
                    if (!jc.is_object()) continue;
                    Card card;
                    card.itemId = getStr(jc, "item", "");
                    card.col = getInt(jc, "col", 0);
                    card.row = getInt(jc, "row", 0);
                    card.w = getInt(jc, "w", 1);
                    card.h = getInt(jc, "h", 1);
                    card.snapshotTitle = getStr(jc, "title", "");
                    ObjType t = ObjType::Game;
                    if (typeFromKey(getStr(jc, "type", ""), t)) card.snapshotType = t;
                    else card.snapshotType = typeFromItemId(card.itemId);
                    d.cards.push_back(std::move(card));
                }
            }
            c.desktops.push_back(std::move(d));
        }
    }
    sanitizeConfig(c);
    out = std::move(c);
    return true;
}

std::string serializeConfig(const Config &cfg) {
    json j;
    j["version"] = 2;
    j["theme"] = cfg.theme;
    j["accent"] = cfg.accent;
    j["font"] = cfg.font;
    j["language"] = cfg.language;
    j["animations"] = cfg.animations;
    j["reduceMotion"] = cfg.reduceMotion;
    j["wallpaperEffects"] = cfg.wallpaperEffects;
    j["clock24"] = cfg.clock24;
    j["uiScale"] = cfg.uiScale;
    j["libraryDetails"] = cfg.libraryDetails;
    j["activeDesktop"] = cfg.activeDesktop;
    j["desktopWrap"] = cfg.desktopWrap;
    j["contextAnchored"] = cfg.contextAnchored;
    j["showKeyHints"] = cfg.showKeyHints;
    j["sort"] = cfg.sort;
    j["filter"] = cfg.filter;
    j["steamGridDbKey"] = cfg.steamGridDbKey;
    j["selectedProfileUid"] = cfg.selectedProfileUid;
    j["lockScreen"] = cfg.lockScreen;
    if (!cfg.lockSalt.empty()) j["lockSalt"] = cfg.lockSalt;
    if (!cfg.lockHash.empty()) j["lockHash"] = cfg.lockHash;
    if (cfg.lockLength > 0) j["lockLength"] = cfg.lockLength;
    j["firstRun"] = cfg.firstRun;

    json items = json::object();
    for (const auto &kv : cfg.items) {
        const ItemState &st = kv.second;
        if (!st.favorite && st.customTitle.empty() && st.lastPlayed == 0 && st.cover == "auto") continue;
        json ji;
        if (st.favorite) ji["favorite"] = true;
        if (!st.customTitle.empty()) ji["customTitle"] = st.customTitle;
        if (st.lastPlayed != 0) ji["lastPlayed"] = st.lastPlayed;
        if (st.cover != "auto") ji["cover"] = st.cover;
        items[kv.first] = std::move(ji);
    }
    j["items"] = std::move(items);

    json desktops = json::array();
    for (const Desktop &d : cfg.desktops) {
        json jd;
        jd["name"] = d.name;
        jd["wallpaper"] = d.wallpaper;
        json cards = json::array();
        for (const Card &c : d.cards) {
            json jc;
            jc["item"] = c.itemId;
            jc["col"] = c.col;
            jc["row"] = c.row;
            jc["w"] = c.w;
            jc["h"] = c.h;
            jc["title"] = c.snapshotTitle;
            jc["type"] = typeKey(typeFromItemId(c.itemId));
            cards.push_back(std::move(jc));
        }
        jd["cards"] = std::move(cards);
        desktops.push_back(std::move(jd));
    }
    j["desktops"] = std::move(desktops);
    return j.dump(2);
}

// ---------------------------------------------------------------------------
// Placement helpers
// ---------------------------------------------------------------------------

bool cardFits(const Desktop &d, int col, int row, int w, int h, int ignoreCard) {
    if (!fitsInGrid(col, row, w, h) || !isAllowedSize(w, h)) return false;
    for (int i = 0; i < static_cast<int>(d.cards.size()); ++i) {
        if (i == ignoreCard) continue;
        const Card &c = d.cards[static_cast<size_t>(i)];
        if (col < c.col + c.w && col + w > c.col && row < c.row + c.h && row + h > c.row) return false;
    }
    return true;
}

bool findFirstFit(const Desktop &d, int w, int h, int &col, int &row) {
    for (int r = 0; r + h <= kGridRows; ++r) {
        for (int c = 0; c + w <= kGridCols; ++c) {
            if (cardFits(d, c, r, w, h)) {
                col = c;
                row = r;
                return true;
            }
        }
    }
    return false;
}

int findCardIndex(const Desktop &d, const std::string &itemId) {
    for (int i = 0; i < static_cast<int>(d.cards.size()); ++i) {
        if (d.cards[static_cast<size_t>(i)].itemId == itemId) return i;
    }
    return -1;
}

bool placeCard(Desktop &d, const std::string &itemId, ObjType type, const std::string &title, int w, int h, int col,
               int row) {
    if (!isAllowedSize(w, h)) return false;
    if (col < 0 || row < 0) {
        if (!findFirstFit(d, w, h, col, row)) return false;
    } else if (!cardFits(d, col, row, w, h)) {
        return false;
    }
    Card c;
    c.itemId = itemId;
    c.col = col;
    c.row = row;
    c.w = w;
    c.h = h;
    c.snapshotTitle = sanitizeUtf8(title, 80, true);
    if (c.snapshotTitle.empty()) c.snapshotTitle = itemId;
    c.snapshotType = type;
    d.cards.push_back(std::move(c));
    return true;
}

bool itemOnAnyDesktop(const Config &cfg, const std::string &itemId) {
    for (const Desktop &d : cfg.desktops) {
        if (findCardIndex(d, itemId) >= 0) return true;
    }
    return false;
}

void cleanupItemState(Config &cfg) {
    for (auto it = cfg.items.begin(); it != cfg.items.end();) {
        const ItemState &st = it->second;
        bool isDefault = !st.favorite && st.customTitle.empty() && st.lastPlayed == 0 && st.cover == "auto";
        if (isDefault || !isValidItemId(it->first)) {
            it = cfg.items.erase(it);
        } else {
            ++it;
        }
    }
}
