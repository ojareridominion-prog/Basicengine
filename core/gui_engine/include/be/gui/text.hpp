#ifndef BE_GUI_TEXT_HPP
#define BE_GUI_TEXT_HPP

/* ============================================================================
 * Basicengine - GUI: text layout, glyph metrics, font atlas interface
 * ----------------------------------------------------------------------------
 * This module does NOT bundle a font decoder (Rule 4). It exposes a minimal
 * FontAtlas interface and a built-in StubFontAtlas that reports fixed-width
 * metrics for ASCII so the rest of the UI works without a font file.
 *
 * To plug in a real font:
 *   - Subclass FontAtlas (see the STB-ready hook at the bottom of text.cpp).
 *   - Return a non-zero textureId() so the renderer binds the atlas texture.
 *   - Fill Glyph::u0/v0/u1/v1 with normalized atlas coordinates.
 *
 * Conventions
 * -----------
 *   - PositionedGlyph.x is the pen position (left edge) at the glyph's origin.
 *   - PositionedGlyph.y is the BASELINE y coordinate in text-local space
 *     (y grows downward, same as UI coordinates).
 *   - Glyph quad in pixels:
 *       left   = x + glyph.bearingX
 *       top    = y - glyph.bearingY
 *       width  = glyph.width
 *       height = glyph.height
 *   - After drawing a glyph, the pen advances by glyph.advance.
 * ========================================================================== */

#include "be/gui/types.hpp"
#include "platform/export.h"

#include <cstdint>
#include <string>
#include <vector>

namespace be {
namespace gui {

// ============================================================================
// Glyph metrics + atlas UV rect
// ============================================================================
struct Glyph {
    uint32_t codepoint = 0;

    float advance  = 0.0f;   // pen advance after drawing
    float width    = 0.0f;   // glyph quad width  (px)
    float height   = 0.0f;   // glyph quad height (px)
    float bearingX = 0.0f;   // offset from pen to glyph quad left
    float bearingY = 0.0f;   // offset from baseline UP to glyph quad top

    // Normalized atlas UVs [0..1]; (0,0,0,0) => solid-color fallback.
    float u0 = 0.0f, v0 = 0.0f, u1 = 0.0f, v1 = 0.0f;

    bool valid = false;
};

// ============================================================================
// FontAtlas interface
// ============================================================================
class FontAtlas {
public:
    virtual ~FontAtlas() = default;

    /* Texture identifier consumed by the renderer's batch. 0 is reserved for
     * the "white pixel" solid-color texture; real atlases must return > 0. */
    virtual uint32_t textureId() const = 0;

    /* Vertical metrics in pixels (already scaled to the atlas's nominal size). */
    virtual float lineHeight() const = 0;
    virtual float ascent()     const = 0;   // baseline -> top of line
    virtual float descent()    const = 0;   // baseline -> bottom of line
    virtual float fontSize()   const = 0;   // nominal pixel size

    /* Glyph lookup. Must return a valid Glyph for the space character ' '
     * (advance > 0, valid == true), and for any missing codepoint should
     * return a glyph with valid == false (or a fallback box). */
    virtual bool  hasGlyph(uint32_t codepoint) const = 0;
    virtual Glyph getGlyph(uint32_t codepoint) const = 0;
};

// ============================================================================
// StubFontAtlas — fixed-metric fallback (no font file required)
// ----------------------------------------------------------------------------
 * All ASCII 0x20..0x7E get identical metrics: 8 px advance, 6x10 quad.
 * Missing codepoints return valid == false, but layoutText falls back to
 * the space advance so text never collapses.
 *
 * textureId() returns 0 => renderer emits solid-colored rectangles for each
 * glyph. This is intentionally crude but functional.
 * ==========================================================================
 */
class BE_API StubFontAtlas final : public FontAtlas {
public:
    StubFontAtlas(float pixelSize = 14.0f);

    uint32_t textureId() const override { return 0; }
    float    lineHeight() const override { return m_lineHeight; }
    float    ascent()     const override { return m_ascent; }
    float    descent()    const override { return m_descent; }
    float    fontSize()   const override { return m_pixelSize; }

    bool  hasGlyph(uint32_t codepoint) const override;
    Glyph getGlyph(uint32_t codepoint) const override;

private:
    float m_pixelSize;
    float m_lineHeight;
    float m_ascent;
    float m_descent;
    float m_advance;
};

// ============================================================================
// Text layout
// ============================================================================
struct TextLayoutConfig {
    float maxWidth       = 1.0e6f;   // wrap when exceeding this width (px)
    float lineSpacing    = 1.0f;     // multiplier of atlas lineHeight
    bool  wrapWords      = true;     // wrap at word boundaries (spaces)
    bool  breakLongWords = true;     // split over-long words char-by-char
};

struct PositionedGlyph {
    Glyph glyph;
    float x = 0.0f;   // pen position
    float y = 0.0f;   // baseline y
};

struct TextLayoutResult {
    std::vector<PositionedGlyph> glyphs;
    float width     = 0.0f;
    float height    = 0.0f;
    int   lineCount = 0;
};

/* Lay out `text` with `atlas`. Handles '\n' as explicit line breaks, wraps
 * at word boundaries when maxWidth is exceeded, and optionally breaks long
 * words. Returns glyph positions relative to (0, 0) where y=0 is the first
 * line's baseline minus ascent (i.e. top of the text block). */
BE_API TextLayoutResult layoutText(const FontAtlas& atlas,
                                   const std::string& text,
                                   const TextLayoutConfig& cfg);

/* Measure text without keeping glyph positions (only width/height). */
BE_API TextLayoutResult measureText(const FontAtlas& atlas,
                                    const std::string& text,
                                    const TextLayoutConfig& cfg);

} // namespace gui
} // namespace be

#endif // BE_GUI_TEXT_HPP
