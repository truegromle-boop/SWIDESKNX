#pragma once

#include "gfx.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

enum class FontWeight { Regular = 0, Medium = 1, SemiBold = 2, Bold = 3 };

struct TextStyle {
    FontWeight weight = FontWeight::Regular;
    float size = 16.0f;
    RGBA color = rgb(255, 255, 255);
};

using ResourceLoader = std::function<bool(const std::string &, std::vector<uint8_t> &)>;

class TextRenderer {
public:
    TextRenderer();
    ~TextRenderer();
    TextRenderer(const TextRenderer &) = delete;
    TextRenderer &operator=(const TextRenderer &) = delete;

    // customFont (optional loader path) replaces all four Inter weights with one TTF.
    bool init(const ResourceLoader &loader, const std::string &customFont = std::string());
    bool ready() const;
    // Global text scale (accessibility / TV readability). Applies to metrics
    // and rendering uniformly so layout code keeps working in logical pixels.
    void setScale(float scale);
    float scale() const;

    float width(FontWeight w, float size, const std::string &utf8) const;
    float width(const TextStyle &st, const std::string &utf8) const;
    float ascent(FontWeight w, float size) const;
    float lineHeight(FontWeight w, float size) const;

    // x = left, y = top of the text box.
    void draw(Canvas &c, float x, float y, const TextStyle &st, const std::string &utf8) const;
    // Align helpers.
    void drawCentered(Canvas &c, float cx, float y, const TextStyle &st, const std::string &utf8) const;
    void drawRight(Canvas &c, float right, float y, const TextStyle &st, const std::string &utf8) const;

    std::string ellipsize(float maxW, const TextStyle &st, const std::string &utf8) const;
    void drawEllipsized(Canvas &c, float x, float y, float maxW, const TextStyle &st, const std::string &utf8) const;
    std::vector<std::string> wrap(float maxW, const TextStyle &st, const std::string &utf8, int maxLines) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// UTF-8 helpers (shared).
std::vector<uint32_t> utf8Decode(const std::string &s);
std::string utf8Encode(const std::vector<uint32_t> &cps);
std::string utf8Encode(uint32_t cp);
std::string toLowerRu(const std::string &s);
