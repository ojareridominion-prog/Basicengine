/* ============================================================================
 * Basicengine - GUI: renderer glue implementation
 * ----------------------------------------------------------------------------
 * Pure C++17, zero OS headers (Rule 1).
 *
 * Batching strategy
 * -----------------
 * Primitives append vertices/indices to `UIBatch`. A new `UIDrawCmd` is
 * emitted whenever the current texture or clip rect changes, so the consumer
 * can issue one draw call per command. Texture 0 is the "white pixel" texture
 * (used for solid-color boxes, borders and stub glyphs).
 *
 * Vertex order
 * ------------
 *   Each quad contributes 4 vertices (TL, TR, BR, BL) and 6 indices
 *   (0,1,2 0,2,3) relative to the quad's base vertex.
 * ========================================================================== */

#include "be/gui/renderer_glue.hpp"
#include "be/gui/widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace be {
namespace gui {

// ============================================================================
// UIRenderer
// ============================================================================
UIRenderer::UIRenderer() = default;

void UIRenderer::begin() {
    m_batch.clear();
    m_curTex      = 0;
    m_curClip     = Rect{};
    m_curClipOn   = false;

    m_cmdTex        = 0;
    m_cmdClip       = Rect{};
    m_cmdClipOn     = false;
    m_cmdIndexStart = 0;
    m_cmdIndexCount = 0;
    m_hasCmd        = false;

    ensureCmd();
}

void UIRenderer::end() {
    finalizeCmd();
}

void UIRenderer::ensureCmd() {
    if (!m_hasCmd) {
        m_cmdTex        = m_curTex;
        m_cmdClip       = m_curClip;
        m_cmdClipOn     = m_curClipOn;
        m_cmdIndexStart = static_cast<uint32_t>(m_batch.indices.size());
        m_cmdIndexCount = 0;
        m_hasCmd        = true;
    }
}

void UIRenderer::finalizeCmd() {
    if (!m_hasCmd) return;
    if (m_cmdIndexCount > 0) {
        UIDrawCmd cmd;
        cmd.texture        = m_cmdTex;
        cmd.indexOffset    = m_cmdIndexStart;
        cmd.indexCount     = m_cmdIndexCount;
        cmd.scissor        = m_cmdClip;
        cmd.scissorEnabled = m_cmdClipOn;
        m_batch.commands.push_back(cmd);
    }
    m_hasCmd = false;
}

void UIRenderer::setTexture(uint32_t textureId) {
    if (textureId == m_curTex) return;
    // Texture changed: finalize the current command, start a new one.
    finalizeCmd();
    m_curTex = textureId;
    ensureCmd();
}

void UIRenderer::setClipRect(const Rect& clip, bool enabled) {
    if (enabled == m_curClipOn && (!enabled || clip == m_curClip)) return;
    finalizeCmd();
    m_curClip   = clip;
    m_curClipOn = enabled;
    ensureCmd();
}

// ============================================================================
// Vertex helpers
// ============================================================================
void UIRenderer::addVertex(float x, float y, float u, float v, const Color& c) {
    UIVertex vert;
    vert.x = x;  vert.y = y;
    vert.u = u;  vert.v = v;
    vert.r = c.r; vert.g = c.g; vert.b = c.b; vert.a = c.a;
    m_batch.vertices.push_back(vert);
}

void UIRenderer::addTexturedQuad(const Vec2& p0, const Vec2& p1,
                                 const Vec2& p2, const Vec2& p3,
                                 float u0, float v0, float u1, float v1,
                                 const Color& c) {
    ensureCmd();
    const uint32_t base = static_cast<uint32_t>(m_batch.vertices.size());

    addVertex(p0.x, p0.y, u0, v0, c);   // TL
    addVertex(p1.x, p1.y, u1, v0, c);   // TR
    addVertex(p2.x, p2.y, u1, v1, c);   // BR
    addVertex(p3.x, p3.y, u0, v1, c);   // BL

    m_batch.indices.push_back(base + 0);
    m_batch.indices.push_back(base + 1);
    m_batch.indices.push_back(base + 2);
    m_batch.indices.push_back(base + 0);
    m_batch.indices.push_back(base + 2);
    m_batch.indices.push_back(base + 3);

    m_cmdIndexCount += 6;
}

void UIRenderer::addQuad(const Vec2& p0, const Vec2& p1,
                         const Vec2& p2, const Vec2& p3,
                         float u0, float v0, float u1, float v1,
                         const Color& c) {
    addTexturedQuad(p0, p1, p2, p3, u0, v0, u1, v1, c);
}

// ============================================================================
// Primitives
// ============================================================================
void UIRenderer::emitBox(const Rect& rect, const Color& color) {
    if (rect.w <= 0.0f || rect.h <= 0.0f) return;
    setTexture(0);   // solid color -> white pixel
    const Vec2 tl{ rect.x,         rect.y          };
    const Vec2 tr{ rect.x + rect.w, rect.y          };
    const Vec2 br{ rect.x + rect.w, rect.y + rect.h };
    const Vec2 bl{ rect.x,         rect.y + rect.h };
    // White-pixel convention: sample (0.5, 0.5)
    addQuad(tl, tr, br, bl, 0.5f, 0.5f, 0.5f, 0.5f, color);
}

void UIRenderer::emitBorder(const Rect& rect, float thickness, const Color& color) {
    if (rect.w <= 0.0f || rect.h <= 0.0f || thickness <= 0.0f) return;

    // Clamp thickness so borders don't overlap interior on tiny boxes
    const float tx = std::min(thickness, rect.w * 0.5f);
    const float ty = std::min(thickness, rect.h * 0.5f);

    // Top
    emitBox(Rect{ rect.x, rect.y, rect.w, ty }, color);
    // Bottom
    emitBox(Rect{ rect.x, rect.y + rect.h - ty, rect.w, ty }, color);
    // Left
    emitBox(Rect{ rect.x, rect.y + ty, tx, rect.h - ty * 2.0f }, color);
    // Right
    emitBox(Rect{ rect.x + rect.w - tx, rect.y + ty,
                  tx, rect.h - ty * 2.0f }, color);
}

void UIRenderer::emitGlyph(const Glyph& glyph, const Vec2& baselinePos,
                           const Color& color) {
    if (!glyph.valid || glyph.width <= 0.0f || glyph.height <= 0.0f) return;

    // Callers should set the atlas texture before emitting; we do NOT change
    // texture here. The typical pattern is:
    //    renderer.setTexture(atlas.textureId());
    //    for each positioned glyph: renderer.emitGlyph(...)
    //
    // Glyph rect (pixels):
    //   left   = baselinePos.x + bearingX
    //   top    = baselinePos.y - bearingY
    const float left = baselinePos.x + glyph.bearingX;
    const float top  = baselinePos.y - glyph.bearingY;
    const float w    = glyph.width;
    const float h    = glyph.height;

    const Vec2 tl{ left,       top       };
    const Vec2 tr{ left + w,   top       };
    const Vec2 br{ left + w,   top + h   };
    const Vec2 bl{ left,       top + h   };

    if (glyph.u0 == 0.0f && glyph.v0 == 0.0f &&
        glyph.u1 == 0.0f && glyph.v1 == 0.0f) {
        // Solid-color fallback (e.g. StubFontAtlas): sample white pixel
        addQuad(tl, tr, br, bl, 0.5f, 0.5f, 0.5f, 0.5f, color);
    } else {
        addQuad(tl, tr, br, bl,
                glyph.u0, glyph.v0, glyph.u1, glyph.v1, color);
    }
}

void UIRenderer::emitLine(const Vec2& a, const Vec2& b,
                          float thickness, const Color& color) {
    if (thickness <= 0.0f) return;
    const Vec2 dir{ b.x - a.x, b.y - a.y };
    const float lenSq = dir.x * dir.x + dir.y * dir.y;
    if (lenSq < 1.0e-8f) return;

    const float invLen = 1.0f / std::sqrt(lenSq);
    const Vec2  n{ -dir.y * invLen * (thickness * 0.5f),
                    dir.x * invLen * (thickness * 0.5f) };

    setTexture(0);

    const Vec2 p0{ a.x + n.x, a.y + n.y };
    const Vec2 p1{ b.x + n.x, b.y + n.y };
    const Vec2 p2{ b.x - n.x, b.y - n.y };
    const Vec2 p3{ a.x - n.x, a.y - n.y };

    addQuad(p0, p1, p2, p3, 0.5f, 0.5f, 0.5f, 0.5f, color);
}

void UIRenderer::emitNineSlice(const Rect& dst,
                               uint32_t textureId,
                               const Vec2& textureSize,
                               const EdgeInsets& borders,
                               const Color& color) {
    if (dst.w <= 0.0f || dst.h <= 0.0f) return;
    if (textureSize.x <= 0.0f || textureSize.y <= 0.0f) return;

    setTexture(textureId);

    // Clamp borders so they don't overlap on small dst rectangles
    float bl = borders.left, br = borders.right;
    float bt = borders.top,  bb = borders.bottom;
    if (bl + br > dst.w) {
        const float s = dst.w / (bl + br);
        bl *= s; br *= s;
    }
    if (bt + bb > dst.h) {
        const float s = dst.h / (bt + bb);
        bt *= s; bb *= s;
    }

    // Destination column edges (x): [x0, x1, x2, x3]
    const float x0 = dst.x;
    const float x1 = dst.x + bl;
    const float x2 = dst.x + dst.w - br;
    const float x3 = dst.x + dst.w;

    // Destination row edges (y)
    const float y0 = dst.y;
    const float y1 = dst.y + bt;
    const float y2 = dst.y + dst.h - bb;
    const float y3 = dst.y + dst.h;

    // UV edges (normalized)
    const float u0 = 0.0f;
    const float u1 = bl / textureSize.x;
    const float u2 = (textureSize.x - br) / textureSize.x;
    const float u3 = 1.0f;

    const float v0 = 0.0f;
    const float v1 = bt / textureSize.y;
    const float v2 = (textureSize.y - bb) / textureSize.y;
    const float v3 = 1.0f;

    // 9-slice grid: emit 9 textured quads. Corners use fixed sizes, edges
    // stretch, center stretches both axes.
    const float dx[4] = { x0, x1, x2, x3 };
    const float dy[4] = { y0, y1, y2, y3 };
    const float du[4] = { u0, u1, u2, u3 };
    const float dv[4] = { v0, v1, v2, v3 };

    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            const float xl = dx[col], xr = dx[col + 1];
            const float yt = dy[row], yb = dy[row + 1];
            const float ul = du[col], ur = du[col + 1];
            const float vt = dv[row], vb = dv[row + 1];

            if (xr <= xl || yb <= yt) continue;

            const Vec2 p0{ xl, yt };
            const Vec2 p1{ xr, yt };
            const Vec2 p2{ xr, yb };
            const Vec2 p3{ xl, yb };

            addTexturedQuad(p0, p1, p2, p3, ul, vt, ur, vb, color);
        }
    }
}

// ============================================================================
// Widget rendering helpers (declared in renderer_glue.hpp)
// ============================================================================
namespace {

Color stateColorForButton(const Widget& w) {
    switch (w.state) {
        case WidgetState::Hovered:  return w.hoverColor;
        case WidgetState::Pressed:  return w.pressedColor;
        case WidgetState::Disabled: return w.disabledColor;
        default:                    return w.normalColor;
    }
}

void drawButtonText(const Widget& w, UIRenderer& r,
                    const FontAtlas* atlas) {
    if (!atlas || w.label.empty()) return;

    TextLayoutConfig cfg;
    cfg.wrapWords = false;
    cfg.maxWidth  = 1.0e6f;

    TextLayoutResult lay = layoutText(*atlas, w.label, cfg);

    const float textW = lay.width;
    const float textH = lay.height;
    const float tx = w.rect.centerX() - textW * 0.5f;
    const float ty = w.rect.centerY() - textH * 0.5f + atlas->ascent();

    r.setTexture(atlas->textureId());
    r.setClipRect(w.clip, true);

    for (const PositionedGlyph& pg : lay.glyphs) {
        const Vec2 baseline{ tx + pg.x, ty + (pg.y - atlas->ascent()) };
        r.emitGlyph(pg.glyph, baseline, w.textColor);
    }
}

void drawSlider(const Widget& w, UIRenderer& r) {
    const float knobR = static_cast<float>(w.knobSize) * 0.5f;
    const float trackThickness = static_cast<float>(w.trackThickness);

    // Track area (full width minus knob diameter on both sides)
    const float trackX = w.rect.x + knobR;
    const float trackW = std::max(1.0f, w.rect.w - knobR * 2.0f);
    const float trackY = w.rect.centerY();

    // Normalized value -> knob center x
    const float range = (w.maxValue - w.minValue);
    const float t = (range > 0.0f)
                  ? std::clamp((w.value - w.minValue) / range, 0.0f, 1.0f)
                  : 0.0f;
    const float knobX = trackX + trackW * t;

    // Track background
    r.setTexture(0);
    r.emitBox(Rect{ trackX, trackY - trackThickness * 0.5f,
                    trackW, trackThickness }, w.trackColor);

    // Filled portion
    r.emitBox(Rect{ trackX, trackY - trackThickness * 0.5f,
                    (knobX - trackX), trackThickness }, w.fillColor);

    // Knob (as a box for simplicity; a circle could be drawn by the caller
    // with a shader or atlas — kept as a box here for cross-backend safety)
    r.emitBox(Rect{ knobX - knobR, trackY - knobR, knobR * 2.0f, knobR * 2.0f },
              w.knobColor);
}

void drawLabelText(const Widget& w, UIRenderer& r, const FontAtlas* atlas) {
    if (!atlas || w.label.empty()) return;

    TextLayoutConfig cfg;
    cfg.wrapWords = true;
    cfg.maxWidth  = std::max(1.0f, w.rect.w);

    TextLayoutResult lay = layoutText(*atlas, w.label, cfg);

    const float tx = w.rect.x;
    const float ty = w.rect.y + atlas->ascent();

    r.setTexture(atlas->textureId());
    r.setClipRect(w.clip, true);

    for (const PositionedGlyph& pg : lay.glyphs) {
        const Vec2 baseline{ tx + pg.x, ty + (pg.y - atlas->ascent()) };
        r.emitGlyph(pg.glyph, baseline, w.textColor);
    }
}

} // namespace

// ----------------------------------------------------------------------------
// renderWidget
// ----------------------------------------------------------------------------
void renderWidget(const Widget& w, UIRenderer& renderer, const FontAtlas* atlas) {
    if (!w.visible) return;

    // All widget drawing is clipped to the widget's clip rect
    renderer.setClipRect(w.clip, true);

    switch (w.type) {
        case WidgetType::Panel:
            renderer.setTexture(0);
            renderer.emitBox(w.rect, w.backgroundColor);
            if (w.borderWidth > 0.0f) {
                renderer.emitBorder(w.rect, w.borderWidth, w.borderColor);
            }
            break;

        case WidgetType::Menu:
            renderer.setTexture(0);
            renderer.emitBox(w.rect, w.backgroundColor);
            if (w.borderWidth > 0.0f) {
                renderer.emitBorder(w.rect, w.borderWidth, w.borderColor);
            }
            break;

        case WidgetType::Button: {
            renderer.setTexture(0);
            renderer.emitBox(w.rect, stateColorForButton(w));
            drawButtonText(w, renderer, atlas);
            break;
        }

        case WidgetType::Slider: {
            // Slider background (subtle)
            renderer.setTexture(0);
            renderer.emitBox(w.rect, Color{ 0.10f, 0.10f, 0.10f, 0.0f });
            drawSlider(w, renderer);
            break;
        }

        case WidgetType::Label:
            drawLabelText(w, renderer, atlas);
            break;

        case WidgetType::None:
        default:
            break;
    }
}

// ----------------------------------------------------------------------------
// renderWidgets
// ----------------------------------------------------------------------------
void renderWidgets(const UIContext& ctx, UIRenderer& renderer,
                   const FontAtlas* atlas) {
    // Draw list is already in back-to-front order (earlier = drawn first)
    for (const Widget* w : ctx.drawList()) {
        if (w) renderWidget(*w, renderer, atlas);
    }
}

} // namespace gui
} // namespace be
