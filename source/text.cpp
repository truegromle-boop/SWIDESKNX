#include "text.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include "../vendor/stb_truetype.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

std::vector<uint32_t> utf8Decode(const std::string &s) {
    std::vector<uint32_t> out;
    size_t i = 0;
    while (i < s.size()) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        uint32_t cp = 0;
        size_t len = 1;
        if (c < 0x80) {
            cp = c;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
            cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3F);
            len = 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
            cp = ((c & 0x0F) << 12) | ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 6) |
                 (static_cast<unsigned char>(s[i + 2]) & 0x3F);
            len = 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
            cp = ((c & 0x07) << 18) | ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 12) |
                 ((static_cast<unsigned char>(s[i + 2]) & 0x3F) << 6) | (static_cast<unsigned char>(s[i + 3]) & 0x3F);
            len = 4;
        } else {
            cp = 0xFFFD;
        }
        if (cp == 0) cp = 0xFFFD;
        out.push_back(cp);
        i += len;
    }
    return out;
}

std::string utf8Encode(uint32_t cp) {
    std::string s;
    if (cp < 0x80) {
        s.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        s.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        s.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        s.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        s.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    return s;
}

std::string utf8Encode(const std::vector<uint32_t> &cps) {
    std::string s;
    for (uint32_t cp : cps) s += utf8Encode(cp);
    return s;
}

std::string toLowerRu(const std::string &s) {
    std::vector<uint32_t> cps = utf8Decode(s);
    for (uint32_t &cp : cps) {
        if (cp >= 'A' && cp <= 'Z') cp = cp - 'A' + 'a';
        else if (cp >= 0x0410 && cp <= 0x042F) cp = cp - 0x0410 + 0x0430; // А-Я -> а-я
        else if (cp == 0x0401) cp = 0x0451;                               // Ё -> ё
    }
    return utf8Encode(cps);
}

namespace {
const char *kFontFiles[4] = {
    "fonts/Inter-Regular.ttf",
    "fonts/Inter-Medium.ttf",
    "fonts/Inter-SemiBold.ttf",
    "fonts/Inter-Bold.ttf",
};

struct Glyph {
    int w = 0, h = 0, xoff = 0, yoff = 0;
    float advance = 0.0f;
    std::vector<uint8_t> bitmap;
};
} // namespace

struct TextRenderer::Impl {
    std::vector<uint8_t> data[4];
    stbtt_fontinfo fonts[4];
    bool ok[4] = {false, false, false, false};
    bool ready = false;
    float textScale = 1.0f;
    mutable std::unordered_map<uint64_t, Glyph> cache;

    int pxOf(float size) const { return std::max(1, static_cast<int>(std::lround(size * textScale))); }

    const Glyph &glyph(int fi, uint32_t cp, int px) const {
        uint64_t key = (static_cast<uint64_t>(fi) << 48) | (static_cast<uint64_t>(cp & 0xFFFFF) << 12) |
                       static_cast<uint64_t>(px & 0xFFF);
        auto it = cache.find(key);
        if (it != cache.end()) return it->second;
        Glyph g;
        if (ok[fi] && cp != 0) {
            float scale = stbtt_ScaleForMappingEmToPixels(&fonts[fi], static_cast<float>(px));
            int adv = 0, lsb = 0;
            stbtt_GetCodepointHMetrics(&fonts[fi], static_cast<int>(cp), &adv, &lsb);
            g.advance = adv * scale;
            if (cp != ' ' && cp != 0x00A0) {
                int w = 0, h = 0, xo = 0, yo = 0;
                unsigned char *bmp = stbtt_GetCodepointBitmap(&fonts[fi], 0, scale, static_cast<int>(cp), &w, &h, &xo, &yo);
                if (bmp && w > 0 && h > 0) {
                    g.w = w;
                    g.h = h;
                    g.xoff = xo;
                    g.yoff = yo;
                    g.bitmap.assign(bmp, bmp + static_cast<size_t>(w) * h);
                }
                if (bmp) stbtt_FreeBitmap(bmp, nullptr);
            }
        } else {
            g.advance = 0.0f;
        }
        auto res = cache.emplace(key, std::move(g));
        return res.first->second;
    }

    float ascentPx(int fi, int px) const {
        if (!ok[fi]) return px * 0.75f;
        float scale = stbtt_ScaleForMappingEmToPixels(&fonts[fi], static_cast<float>(px));
        int asc = 0, desc = 0, gap = 0;
        stbtt_GetFontVMetrics(&fonts[fi], &asc, &desc, &gap);
        return asc * scale;
    }

    float lineHeightPx(int fi, int px) const {
        if (!ok[fi]) return px * 1.25f;
        float scale = stbtt_ScaleForMappingEmToPixels(&fonts[fi], static_cast<float>(px));
        int asc = 0, desc = 0, gap = 0;
        stbtt_GetFontVMetrics(&fonts[fi], &asc, &desc, &gap);
        return (asc - desc + gap) * scale;
    }

    float kern(int fi, uint32_t prev, uint32_t cp, int px) const {
        if (!ok[fi] || prev == 0) return 0.0f;
        float scale = stbtt_ScaleForMappingEmToPixels(&fonts[fi], static_cast<float>(px));
        return stbtt_GetCodepointKernAdvance(&fonts[fi], static_cast<int>(prev), static_cast<int>(cp)) * scale;
    }
};

TextRenderer::TextRenderer() : impl_(new Impl()) {}
TextRenderer::~TextRenderer() = default;

bool TextRenderer::init(const ResourceLoader &loader, const std::string &customFont) {
    impl_->ready = true;
    impl_->cache.clear();
    for (int i = 0; i < 4; ++i) {
        impl_->ok[i] = false;
        impl_->data[i].clear();
    }
    if (!customFont.empty()) {
        if (loader(customFont, impl_->data[0]) && impl_->data[0].size() >= 100) {
            int offset = stbtt_GetFontOffsetForIndex(impl_->data[0].data(), 0);
            if (offset >= 0 && stbtt_InitFont(&impl_->fonts[0], impl_->data[0].data(), offset)) {
                // One custom TTF is reused for all four weights (Regular/Medium/SemiBold/Bold).
                impl_->ok[0] = true;
                for (int i = 1; i < 4; ++i) {
                    impl_->fonts[i] = impl_->fonts[0];
                    impl_->ok[i] = true;
                }
                return true;
            }
        }
        impl_->ready = false;
        return false;
    }
    for (int i = 0; i < 4; ++i) {
        if (!loader(kFontFiles[i], impl_->data[i]) || impl_->data[i].size() < 100) {
            impl_->ready = false;
            continue;
        }
        int offset = stbtt_GetFontOffsetForIndex(impl_->data[i].data(), 0);
        if (offset < 0 || !stbtt_InitFont(&impl_->fonts[i], impl_->data[i].data(), offset)) {
            impl_->ready = false;
            continue;
        }
        impl_->ok[i] = true;
    }
    return impl_->ready;
}

bool TextRenderer::ready() const { return impl_ && impl_->ready; }

void TextRenderer::setScale(float scale) {
    if (!impl_) return;
    impl_->textScale = std::clamp(scale, 0.75f, 1.5f);
}

float TextRenderer::scale() const { return impl_ ? impl_->textScale : 1.0f; }

float TextRenderer::width(FontWeight w, float size, const std::string &utf8) const {
    int fi = static_cast<int>(w);
    int px = impl_->pxOf(size);
    auto cps = utf8Decode(utf8);
    float total = 0.0f;
    uint32_t prev = 0;
    for (uint32_t cp : cps) {
        total += impl_->kern(fi, prev, cp, px);
        total += impl_->glyph(fi, cp, px).advance;
        prev = cp;
    }
    return total;
}

float TextRenderer::width(const TextStyle &st, const std::string &utf8) const { return width(st.weight, st.size, utf8); }

float TextRenderer::ascent(FontWeight w, float size) const {
    return impl_->ascentPx(static_cast<int>(w), impl_->pxOf(size));
}

float TextRenderer::lineHeight(FontWeight w, float size) const {
    return impl_->lineHeightPx(static_cast<int>(w), impl_->pxOf(size));
}

void TextRenderer::draw(Canvas &c, float x, float y, const TextStyle &st, const std::string &utf8) const {
    if (utf8.empty() || st.color.a == 0) return;
    int fi = static_cast<int>(st.weight);
    int px = impl_->pxOf(st.size);
    auto cps = utf8Decode(utf8);
    float asc = impl_->ascentPx(fi, px);
    float baseY = std::round(y + asc);
    float penX = x;
    uint32_t prev = 0;
    for (uint32_t cp : cps) {
        penX += impl_->kern(fi, prev, cp, px);
        const Glyph &g = impl_->glyph(fi, cp, px);
        if (g.w > 0 && g.h > 0) {
            int gx = static_cast<int>(std::lround(penX)) + g.xoff;
            int gy = static_cast<int>(baseY) + g.yoff;
            for (int row = 0; row < g.h; ++row) {
                const uint8_t *src = g.bitmap.data() + static_cast<size_t>(row) * g.w;
                int ty = gy + row;
                if (ty < 0 || ty >= c.h) continue;
                for (int col = 0; col < g.w; ++col) {
                    uint8_t cov = src[col];
                    if (!cov) continue;
                    int tx = gx + col;
                    if (tx < 0 || tx >= c.w) continue;
                    c.blendPixelCoverage(tx, ty, st.color, static_cast<float>(cov) / 255.0f);
                }
            }
        }
        penX += g.advance;
        prev = cp;
    }
}

void TextRenderer::drawCentered(Canvas &c, float cx, float y, const TextStyle &st, const std::string &utf8) const {
    float w = width(st, utf8);
    draw(c, cx - w * 0.5f, y, st, utf8);
}

void TextRenderer::drawRight(Canvas &c, float right, float y, const TextStyle &st, const std::string &utf8) const {
    float w = width(st, utf8);
    draw(c, right - w, y, st, utf8);
}

std::string TextRenderer::ellipsize(float maxW, const TextStyle &st, const std::string &utf8) const {
    if (width(st, utf8) <= maxW) return utf8;
    const std::string dots = "…";
    float dotsW = width(st, dots);
    auto cps = utf8Decode(utf8);
    int fi = static_cast<int>(st.weight);
    int px = impl_->pxOf(st.size);
    float total = 0.0f;
    uint32_t prev = 0;
    std::vector<uint32_t> out;
    for (uint32_t cp : cps) {
        float k = impl_->kern(fi, prev, cp, px);
        float adv = impl_->glyph(fi, cp, px).advance;
        if (total + k + adv + dotsW > maxW) break;
        total += k + adv;
        out.push_back(cp);
        prev = cp;
    }
    // Trim trailing spaces before ellipsis.
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return utf8Encode(out) + dots;
}

void TextRenderer::drawEllipsized(Canvas &c, float x, float y, float maxW, const TextStyle &st,
                                  const std::string &utf8) const {
    draw(c, x, y, st, ellipsize(maxW, st, utf8));
}

std::vector<std::string> TextRenderer::wrap(float maxW, const TextStyle &st, const std::string &utf8,
                                            int maxLines) const {
    std::vector<std::string> lines;
    if (utf8.empty() || maxLines <= 0) return lines;
    // Split into words preserving spaces.
    std::vector<std::string> words;
    std::string cur;
    for (char ch : utf8) {
        if (ch == ' ') {
            if (!cur.empty()) {
                words.push_back(cur);
                cur.clear();
            }
        } else if (ch == '\n') {
            if (!cur.empty()) {
                words.push_back(cur);
                cur.clear();
            }
            words.push_back("\n");
        } else {
            cur.push_back(ch);
        }
    }
    if (!cur.empty()) words.push_back(cur);

    std::string line;
    size_t i = 0;
    for (; i < words.size(); ++i) {
        const std::string &word = words[i];
        if (word == "\n") {
            lines.push_back(line);
            line.clear();
            if (static_cast<int>(lines.size()) >= maxLines) {
                i++;
                break;
            }
            continue;
        }
        std::string candidate = line.empty() ? word : line + " " + word;
        if (width(st, candidate) <= maxW) {
            line = candidate;
            continue;
        }
        if (!line.empty()) {
            lines.push_back(line);
            line.clear();
            if (static_cast<int>(lines.size()) >= maxLines) break;
        }
        if (width(st, word) <= maxW) {
            line = word;
        } else {
            // Break a single long word by glyphs.
            std::string part;
            auto cps = utf8Decode(word);
            for (uint32_t cp : cps) {
                std::string cand = part + utf8Encode(cp);
                if (width(st, cand) > maxW && !part.empty()) {
                    lines.push_back(part);
                    part = utf8Encode(cp);
                    if (static_cast<int>(lines.size()) >= maxLines) break;
                } else {
                    part = cand;
                }
            }
            line = part;
        }
    }
    if (!line.empty()) {
        if (static_cast<int>(lines.size()) < maxLines) lines.push_back(line);
        else i = words.size() + 1;
    }
    if (static_cast<int>(lines.size()) > maxLines) lines.resize(maxLines);
    // If there is remaining content, ellipsize the last line.
    if (i < words.size() && !lines.empty()) {
        // Reconstruct approximate remainder presence: only add ellipsis if overflowed.
        std::string last = lines.back();
        if (!last.empty() && static_cast<unsigned char>(last.back()) != 0xC2) {
            std::string withDots = last;
            if (width(st, withDots + "…") > maxW) withDots = ellipsize(maxW, st, last);
            else withDots += "…";
            lines.back() = withDots;
        }
    }
    return lines;
}
