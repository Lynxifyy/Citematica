#pragma once

#include "schematic_placement.hpp"
#include <pl/Render.hpp>

namespace litematica::render {

class GhostRenderer {
public:
    GhostRenderer() = default;
    ~GhostRenderer();

    // Must be called on the GL render thread (inside RegisterRenderCallback).
    void draw(const pl::render::RenderContext& ctx,
              const SchematicPlacement& placement,
              float ghostAlpha,
              bool drawWireframe,
              int maxDistanceBlocks);

    void shutdown();

private:
    bool ensurePrograms();

    unsigned int program_ = 0;
    int loc_mvp_ = -1;
    unsigned int vbo_ = 0;
    unsigned int line_vbo_ = 0;
    bool initialized_ = false;
};

} // namespace litematica::render
