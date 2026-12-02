#pragma once

#include <cstdint>
#include <string>

namespace litematica {

struct LitematicaConfig {
    int version = 2;
    bool enabled = true;
    bool render_ghost_blocks = true;
    bool render_wireframe = true;
    bool verifier_overlay = true;
    bool show_hud_summary = true;

    // 0 = All, 1 = SingleLayer, 2 = BelowLayer, 3 = AboveLayer
    int layer_mode = 0;
    int active_layer_y = 64;
    int origin_x = 0;
    int origin_y = 64;
    int origin_z = 0;
    int rotation = 0;
    int render_distance = 48;
    float ghost_alpha = 0.45f;

    // Catalog UI Customization (0 = Minecraft Classic, 1 = Glassmorphic)
    int ui_theme_mode = 0;
    float ui_glass_opacity = 0.72f;
    float ui_corner_radius = 12.0f;
    bool ui_padding_compact = false;
    int ui_grid_columns = 2;
    std::string ui_accent_hex = "#FF55E0FF";

    std::string last_schematic_path;
};

} // namespace litematica
