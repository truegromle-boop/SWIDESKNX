#pragma once

#include "gfx.h"

#include <algorithm>
#include <string>
#include <vector>

struct ThemeDef {
    const char *id;
    const char *name;
};

struct WallpaperDef {
    const char *id;
    const char *nameRu;
    const char *nameEn;
    RGBA c1;
    RGBA c2;
};

struct AccentDef {
    const char *id;
    const char *nameRu;
    const char *nameEn;
    RGBA color;
    RGBA color2;
};

const std::vector<ThemeDef> &themeDefs();
const std::vector<WallpaperDef> &wallpaperDefs();
const std::vector<AccentDef> &accentDefs();
// Theme-scoped accent sets: gradient accents for the glass themes, solid
// classic colours for Win98, Apple system colours for SOCOMA/macOS.
const std::vector<AccentDef> &accentDefsForTheme(const std::string &themeId);
bool accentAvailableForTheme(const std::string &themeId, const std::string &accentId);
int indexOfTheme(const std::string &id);
int indexOfWallpaper(const std::string &id);
int indexOfAccent(const std::string &id);

enum class ThemeChrome { Glass = 0, Win98 = 1, Socoma = 2, MacOS = 3, PSP = 4, SwitchHome = 5, Vita = 6 };

struct Palette {
    ThemeChrome chrome = ThemeChrome::Glass;
    RGBA text;
    RGBA textDim;
    RGBA textFaint;
    RGBA accent;
    RGBA accent2;
    RGBA accentSoft;
    RGBA onAccent;
    RGBA glass;
    RGBA glassHi;
    RGBA glassStrong;
    RGBA stroke;
    RGBA strokeStrong;
    RGBA chip;
    RGBA shadow;
    RGBA danger;
    RGBA warning;
    RGBA success;
    RGBA scrim;
    RGBA widgetTop;
    RGBA widgetBot;
    float cornerScale = 1.0f;
    bool dark = true;
    bool retroBevel = false; // classic 3D bevel chrome (Win98 theme)
};

Palette makePalette(const std::string &themeId, const std::string &accentId);
// Last applied palette (used by shared overlay helpers outside App).
extern const Palette *gActivePalette;

// Decorative wallpaper glows/ribbons can be disabled in Appearance settings.
extern bool gWallpaperEffects;

const Image &wallpaperImage(const std::string &id);
// Custom wallpapers (gallery screenshots): registered by App before rendering; id "album:<path>".
bool isAlbumWallpaperId(const std::string &id);
void setCustomWallpaper(const std::string &id, Image image);
bool hasCustomWallpaper(const std::string &id);
// Fills the whole canvas (or given rect scaled) with the cached low-res procedural wallpaper.
void drawWallpaper(Canvas &c, const std::string &id, float x, float y, float w, float h, float alpha = 1.0f);
// Rounded preview (cover crop).
void drawWallpaperPreview(Canvas &c, const std::string &id, float x, float y, float w, float h, float radius,
                          float alpha = 1.0f);

// Shared color helpers.
inline RGBA alphaOf(RGBA c, uint8_t a) { return RGBA{c.r, c.g, c.b, a}; }
inline RGBA alphaMul(RGBA c, float m) {
    return RGBA{c.r, c.g, c.b, static_cast<uint8_t>(std::clamp(c.a * m, 0.0f, 255.0f))};
}
