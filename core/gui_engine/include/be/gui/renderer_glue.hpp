#ifndef BE_GUI_RENDERER_GLUE_HPP
#define BE_GUI_RENDERER_GLUE_HPP

/* ============================================================================
 * Basicengine - GUI: renderer glue
 * ----------------------------------------------------------------------------
 * Converts UI primitives (boxes, borders, glyphs, lines, nine-slices) into
 * 2D vertex/index buffers consumable by rendering_engine (or any 2D sprite
 * batcher). This module does NOT call any GPU API directly - it produces a
 * UIBatch that the caller feeds into a draw call.
 *
 * Vertex format (UIVertex, 32 bytes)
 * ----------------------------------
 *   float x, y;         // pixel-space position
 *   float u, v;         // normalized texture coords
 *   float r, g, b, a;   // straight-alpha RGBA color
 *
 * Draw command semantics
 * ----------------------
 *   Each UIDrawCmd describes a contiguous index range that must be drawn with
 *   the given texture and scissor rect. Texture 0 is reserved for the
 *   "white pixel" texture (used for solid-color boxes, borders, and stub
 *   glyphs). Consumers must bind a 1x1 white texture for texture ID 0.
 *
 *   Commands are emitted whenever the current texture or clip rect changes.
 *   Consumers typically iterate `batch.commands` and issue one draw call per
 *   command.
 *
 * Integration with rendering_engine
 * ---------------------------------
 *   The caller uploads batch.vertices to a vertex buffer and batch.indices
 *   to an index buffer, then for each command:
 *     1. Bind the texture (texture 0 -> white 1x1).
 *     2. Set the scissor rect if `command.scissorEnabled`.
 *     3. Draw indices [indexOffset .. indexOffset + indexCount).
 *
 *   A ready-to-use "emit primitives for every widget" helper
 *   (renderWidgets) is also provided; it needs be/gui/widgets.hpp and
 *   be/gui/text.hpp, so it lives in renderer_glue.cpp and is declared below
 *   under a forward declaration.
 * ========================================================================== */

#include "be/gui/types.hpp"
#include "be/gui/text.hpp"
#include "platform/export.h"

#include <cstdint>
#include <vector>

namespace be {
namespace gui {

// Forward declaration so we can provide renderWidgets without pulling in
// widgets.hpp here.
struct Widget;
class  UIContext;

// ============================================================================
// Vertex / draw command / batch
// ============================================================================
struct UIVertex {
    float x = 0.0f, y = 0.0f;
    float u = 0.0f, v = 0.0f;
    float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
};

struct UIDrawCmd {
    uint32_t texture        = 0;
    uint32_t indexOffset    = 0;
    uint32_t indexCount     = 0;
    Rect     scissor;
    bool     scissorEnabled = false;
};

struct UIBatch {
    std::vector<UIVertex>  vertices;
    std::vector<uint32_t>  indices;
    std::vector<UIDrawCmd> commands;

    void clear() {
        vertices.clear();
        indices.clear();
        commands.clear();
    }
};

// ============================================================================
// UIRenderer — batching primitive emitter
// ============================================================================
class BE_API UIRenderer {
public:
    UIRenderer();

    /* Reset batch and internal state. Call once per frame before emitting. */
    void begin();

    /* Finalize the current command. After this the batch is complete. */
    void end();

    /* State setters. Changing texture or clip mid-batch automatically
     * finalizes the previous command. */
    void setTexture(uint32_t textureId);
    void setClipRect(const Rect& clip, bool enabled = true);
    void clearClip() { setClipRect(Rect{}, false); }

    // ---- Primitives -------------------------------------------------------

    /* Solid-color rectangle. Texture 0 (white) is bound automatically. */
    void emitBox(const Rect& rect, const Color& color);

    /* Border made of 4 thin boxes. `thickness` is the border width in pixels.
     * `thickness <= 0` or an empty rect is a no-op. */
    void emitBorder(const Rect& rect, float thickness, const Color& color);

    /* Textured glyph quad. `baselinePos` is the pen position at the baseline
     * (see text.hpp for conventions). The atlas texture is bound automatically
     * from `glyph`'s owning atlas — callers pass the atlas's textureId via
     * setTexture() or rely on emitGlyphTextured(). */
    void emitGlyph(const Glyph& glyph, const Vec2& baselinePos, const Color& color);

    /* Axis-aligned or arbitrary line as a rotated quad. */
    void emitLine(const Vec2& a, const Vec2& b, float thickness, const Color& color);

    /* Nine-slice: draw `dst` using `textureId` and `borders` (in source pixels)
     * as the 9-slice insets. All UVs derived from `textureSize` (source
     * texture dimensions). */
    void emitNineSlice(const Rect& dst,
                       uint32_t textureId,
                       const Vec2& textureSize,
                       const EdgeInsets& borders,
                       const Color& color = Color::white());

    // ---- Access -----------------------------------------------------------

    const UIBatch& batch() const { return m_batch; }
    UIBatch&       batch()       { return m_batch; }

private:
    void ensureCmd();
    void finalizeCmd();
    void addVertex(float x, float y, float u, float v, const Color& c);
    void addQuad(const Vec2& p0, const Vec2& p1,
                 const Vec2& p2, const Vec2& p3,
                 float u0, float v0, float u1, float v1,
                 const Color& c);
    void addTexturedQuad(const Vec2& p0, const Vec2& p1,
                         const Vec2& p2, const Vec2& p3,
                         float u0, float v0, float u1, float v1,
                         const Color& c);

    UIBatch m_batch;
    uint32_t m_curTex      = 0;
    Rect     m_curClip;
    bool     m_curClipOn   = false;

    // Current in-progress command
    uint32_t m_cmdTex        = 0;
    Rect     m_cmdClip;
    bool     m_cmdClipOn     = false;
    uint32_t m_cmdIndexStart = 0;
    uint32_t m_cmdIndexCount = 0;
    bool     m_hasCmd        = false;
};

// ============================================================================
// Widget → primitive helpers
// ----------------------------------------------------------------------------
 * Declared here, implemented in renderer_glue.cpp. These pull in widgets.hpp
 * on the implementation side only.
 * ==========================================================================
 */

/* Emit primitives for a single widget. `atlas` may be null; if so, labels
 * and button captions are skipped (their boxes are still drawn). */
BE_API void renderWidget(const Widget& w, UIRenderer& renderer,
                         const FontAtlas* atlas);

/* Emit primitives for every widget touched in the current frame of `ctx`. */
BE_API void renderWidgets(const UIContext& ctx, UIRenderer& renderer,
                          const FontAtlas* atlas);

} // namespace gui
} // namespace be

#endif // BE_GUI_RENDERER_GLUE_HPP
