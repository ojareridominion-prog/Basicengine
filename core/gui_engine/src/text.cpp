/* ============================================================================
 * Basicengine - GUI: text layout + stub font atlas
 * ----------------------------------------------------------------------------
 * Pure C++17, zero OS headers (Rule 1).
 *
 * ============================================================================
 * STB-READY HOOK  (Rule 4: optional third-party dependency)
 * ============================================================================
 * To enable STB_Truetype rendering:
 *
 *   1. Add to CMakeLists.txt (or a separate TU):
 *        option(BE_GUI_USE_STB "Enable STB_Truetype font atlas" OFF)
 *        if(BE_GUI_USE_STB)
 *          target_sources(basicengine PRIVATE third_party/stb_font_atlas.cpp)
 *          target_compile_definitions(basicengine PRIVATE BE_GUI_USE_STB)
 *          target_include_directories(basicengine PRIVATE third_party/stb)
 *        endif()
 *
 *   2. Create third_party/stb_font_atlas.cpp:
 *        #define STB_TRUETYPE_IMPLEMENTATION
 *        #include "stb_truetype.h"
 *        #include "be/gui/text.hpp"
 *        // Implement class STBFontAtlas : public be::gui::FontAtlas { ... };
 *        // Expose factory: be::gui::FontAtlas* createSTBFontAtlas(
 *        //     const char* ttfPath, float pixelSize);
 *
 *   3. At engine startup, instantiate the atlas via the factory and pass it
 *      to UIRenderer-driven code and to text layout calls. The rest of the
 *      GUI code (layoutText, renderWidget, ...) is atlas-agnostic.
 *
 * The FontAtlas interface is intentionally minimal so any backend (STB,
 * FreeType, platform text) can plug in without touching layout or rendering.
 * ========================================================================== */

#include "be/gui/text.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace be {
namespace gui {

namespace {

// Decode one UTF-8 codepoint from `s` starting at `i`. Advances `i` past the
// consumed bytes. On malformed input, consumes 1 byte and returns 0xFFFD
// (replacement character).
uint32_t utf8NextCodepoint(const std::string& s, size_t& i) {
    const uint8_t b0 = static_cast<uint8_t>(s[i]);
    if (b0 < 0x80u) { ++i; return b0; }

    auto cont = [&](size_t k) -> bool {
        return (k < s.size()) &&
               ((static_cast<uint8_t>(s[k]) & 0xC0u) == 0x80u);
    };

    if ((b0 & 0xE0u) == 0xC0u && cont(i + 1)) {
        const uint32_t cp = ((b0 & 0x1Fu) << 6)
                          |  (static_cast<uint8_t>(s[i + 1]) & 0x3Fu);
        i += 2;
        return cp < 0x80u ? 0xFFFDu : cp;
    }
    if ((b0 & 0xF0u) == 0xE0u && cont(i + 1) && cont(i + 2)) {
        const uint32_t cp = ((b0 & 0x0Fu) << 12)
                          | ((static_cast<uint8_t>(s[i + 1]) & 0x3Fu) << 6)
                          |  (static_cast<uint8_t>(s[i + 2]) & 0x3Fu);
        i += 3;
        return (cp < 0x800u) ? 0xFFFDu : cp;
    }
    if ((b0 & 0xF8u) == 0xF0u && cont(i + 1) && cont(i + 2) && cont(i + 3)) {
        const uint32_t cp = ((b0 & 0x07u) << 18)
                          | ((static_cast<uint8_t>(s[i + 1]) & 0x3Fu) << 12)
                          | ((static_cast<uint8_t>(s[i + 2]) & 0x3Fu) << 6)
                          |  (static_cast<uint8_t>(s[i + 3]) & 0x3Fu);
        i += 4;
        return (cp < 0x10000u) ? 0xFFFDu : cp;
    }

    ++i;
    return 0xFFFDu;
}

} // namespace

// ============================================================================
// StubFontAtlas
// ============================================================================
StubFontAtlas::StubFontAtlas(float pixelSize)
    : m_pixelSize(pixelSize),
      m_lineHeight(pixelSize * 1.25f),
      m_ascent(pixelSize * 1.0f),
      m_descent(pixelSize * 0.25f),
      m_advance(pixelSize * 0.6f) {}

bool StubFontAtlas::hasGlyph(uint32_t codepoint) const {
    return codepoint == ' ' || (codepoint >= 0x21u && codepoint <= 0x7Eu);
}

Glyph StubFontAtlas::getGlyph(uint32_t codepoint) const {
    Glyph g;
    g.codepoint = codepoint;

    if (codepoint == ' ') {
        g.advance  = m_advance;
        g.width    = 0.0f;
        g.height   = 0.0f;
        g.bearingX = 0.0f;
        g.bearingY = 0.0f;
        g.u0 = g.v0 = g.u1 = g.v1 = 0.0f;
        g.valid = true;
        return g;
    }
    if (!hasGlyph(codepoint)) {
        // Unknown codepoint: advance by a space so layout doesn't collapse
        g.advance = m_advance;
        g.valid   = false;
        return g;
    }

    g.advance  = m_advance;
    g.width    = m_advance - 2.0f;             // 2 px side bearing
    g.height   = m_pixelSize;
    g.bearingX = 1.0f;
    g.bearingY = m_ascent;
    // No texture -> solid-color fallback (renderer uses UV (0,0,0,0))
    g.u0 = g.v0 = g.u1 = g.v1 = 0.0f;
    g.valid = true;
    return g;
}

// ============================================================================
// Text layout
// ============================================================================
TextLayoutResult layoutText(const FontAtlas& atlas,
                            const std::string& text,
                            const TextLayoutConfig& cfg) {
    TextLayoutResult result;
    if (text.empty()) {
        result.lineCount = 0;
        return result;
    }

    const float lineH = atlas.lineHeight() * cfg.lineSpacing;
    const float ascent = atlas.ascent();

    // Start at x=0 and baseline y=ascent so the first line's top is at y=0.
    float cursorX = 0.0f;
    float cursorY = ascent;
    float maxLineW = 0.0f;
    int   lineCount = 0;

    auto advanceLine = [&]() {
        if (cursorX > maxLineW) maxLineW = cursorX;
        cursorX = 0.0f;
        cursorY += lineH;
        lineCount++;
    };

    // Helper: measure a run of codepoints
    auto measureRun = [&](size_t begin, size_t end) -> float {
        float w = 0.0f;
        size_t k = begin;
        while (k < end) {
            const size_t k0 = k;
            const uint32_t cp = utf8NextCodepoint(text, k);
            (void)k0;
            w += atlas.getGlyph(cp).advance;
        }
        return w;
    };

    size_t i = 0;
    const size_t n = text.size();
    while (i < n) {
        // Explicit newline
        if (text[i] == '\n') {
            advanceLine();
            i++;
            continue;
        }

        // Extract one "word": either a single space, or a maximal run of
        // non-space/non-newline characters. These are ASCII byte tests; a
        // UTF-8 multibyte sequence never begins with 0x20 or 0x0A, so
        // non-ASCII letters stay part of the word.
        size_t wordEnd = i;
        if (text[i] == ' ') {
            wordEnd = i + 1;
        } else {
            while (wordEnd < n && text[wordEnd] != ' ' && text[wordEnd] != '\n') {
                wordEnd++;
            }
        }

        const float wordW = measureRun(i, wordEnd);

        // Wrap at word boundary if adding this word exceeds maxWidth
        if (cfg.wrapWords && cursorX > 0.0f &&
            cursorX + wordW > cfg.maxWidth) {
            advanceLine();
            // Skip a leading space on the new line
            if (text[i] == ' ') {
                i++;
                continue;
            }
        }

        // Break over-long words char-by-char when enabled
        if (cfg.breakLongWords && wordW > cfg.maxWidth &&
            !(text[i] == ' ')) {
            size_t k = i;
            while (k < wordEnd) {
                const uint32_t cp = utf8NextCodepoint(text, k);
                const Glyph g = atlas.getGlyph(cp);
                if (cursorX > 0.0f && cursorX + g.advance > cfg.maxWidth) {
                    advanceLine();
                }
                if (g.valid) {
                    PositionedGlyph pg;
                    pg.glyph = g;
                    pg.x = cursorX;
                    pg.y = cursorY;
                    result.glyphs.push_back(pg);
                }
                cursorX += g.advance;
            }
            i = wordEnd;
            continue;
        }

        // Emit the word glyph-by-glyph (decoding UTF-8)
        {
            size_t k = i;
            while (k < wordEnd) {
                const uint32_t cp = utf8NextCodepoint(text, k);
                const Glyph g = atlas.getGlyph(cp);
                if (g.valid) {
                    PositionedGlyph pg;
                    pg.glyph = g;
                    pg.x = cursorX;
                    pg.y = cursorY;
                    result.glyphs.push_back(pg);
                }
                cursorX += g.advance;
            }
        }
        i = wordEnd;
    }

    // Final line: count it if we emitted any glyphs on it, or if we never
    // counted a line (single-line text with only spaces would otherwise
    // yield lineCount == 0).
    if (cursorX > 0.0f || lineCount == 0) {
        if (cursorX > maxLineW) maxLineW = cursorX;
        lineCount++;
    }

    result.width     = maxLineW;
    result.height    = static_cast<float>(lineCount) * lineH;
    result.lineCount = lineCount;
    return result;
}

// ----------------------------------------------------------------------------
TextLayoutResult measureText(const FontAtlas& atlas,
                             const std::string& text,
                             const TextLayoutConfig& cfg) {
    return layoutText(atlas, text, cfg);
}

} // namespace gui
} // namespace be
