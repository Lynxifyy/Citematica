#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace citematica::ui {

/// Visual theme preset for Citematica's mod menu & HUD overlays.
enum class ThemeMode : uint8_t {
    MinecraftClassic = 0,
    Glassmorphic     = 1,
};

/// Spacing density preset for panels, lists, and grid cards.
enum class PaddingDensity : uint8_t {
    Compact  = 0,
    Spacious = 1,
};

/// Semantic status tone for verifier / placement / action feedback.
enum class StatusTone : uint8_t {
    Info    = 0,
    Success = 1,
    Warning = 2,
    Error   = 3,
};

/// 32-bit packed color byte order expected by pl::modmenu::DrawCommand.
/// SweetLoader's DrawCommand uses 0xAARRGGBB (ARGB) by default; ABGR is
/// provided for backends/shaders that expect 0xAABBGGRR.
enum class ColorFormat : uint8_t {
    ARGB = 0,
    ABGR = 1,
};

namespace color {

[[nodiscard]] constexpr uint8_t alpha(uint32_t argb) noexcept {
    return static_cast<uint8_t>((argb >> 24) & 0xFFu);
}

[[nodiscard]] constexpr uint8_t red(uint32_t argb) noexcept {
    return static_cast<uint8_t>((argb >> 16) & 0xFFu);
}

[[nodiscard]] constexpr uint8_t green(uint32_t argb) noexcept {
    return static_cast<uint8_t>((argb >> 8) & 0xFFu);
}

[[nodiscard]] constexpr uint8_t blue(uint32_t argb) noexcept {
    return static_cast<uint8_t>(argb & 0xFFu);
}

[[nodiscard]] constexpr uint32_t pack_argb(uint8_t a, uint8_t r, uint8_t g, uint8_t b) noexcept {
    return (static_cast<uint32_t>(a) << 24) |
           (static_cast<uint32_t>(r) << 16) |
           (static_cast<uint32_t>(g) << 8)  |
           static_cast<uint32_t>(b);
}

[[nodiscard]] constexpr uint32_t pack_abgr(uint8_t a, uint8_t r, uint8_t g, uint8_t b) noexcept {
    return (static_cast<uint32_t>(a) << 24) |
           (static_cast<uint32_t>(b) << 16) |
           (static_cast<uint32_t>(g) << 8)  |
           static_cast<uint32_t>(r);
}

[[nodiscard]] constexpr uint32_t argb_to_abgr(uint32_t argb) noexcept {
    return (argb & 0xFF00FF00u) |
           ((argb & 0x00FF0000u) >> 16) |
           ((argb & 0x000000FFu) << 16);
}

[[nodiscard]] constexpr uint32_t abgr_to_argb(uint32_t abgr) noexcept {
    return argb_to_abgr(abgr);
}

[[nodiscard]] constexpr uint32_t convert(uint32_t argb, ColorFormat fmt) noexcept {
    return fmt == ColorFormat::ABGR ? argb_to_abgr(argb) : argb;
}

[[nodiscard]] constexpr uint8_t clamp_u8(int value) noexcept {
    return static_cast<uint8_t>(value < 0 ? 0 : (value > 255 ? 255 : value));
}

[[nodiscard]] constexpr float clamp01(float v) noexcept {
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

[[nodiscard]] constexpr uint32_t with_alpha(uint32_t argb, uint8_t a) noexcept {
    return (argb & 0x00FFFFFFu) | (static_cast<uint32_t>(a) << 24);
}

[[nodiscard]] constexpr uint32_t with_alpha_f(uint32_t argb, float alpha_01) noexcept {
    const auto a = static_cast<uint8_t>(clamp01(alpha_01) * 255.0f + 0.5f);
    return with_alpha(argb, a);
}

[[nodiscard]] constexpr uint32_t scale_alpha(uint32_t argb, float factor) noexcept {
    const float a = static_cast<float>(alpha(argb)) * (factor < 0.0f ? 0.0f : factor);
    return with_alpha(argb, clamp_u8(static_cast<int>(a + 0.5f)));
}

[[nodiscard]] constexpr uint32_t lerp(uint32_t c0, uint32_t c1, float t) noexcept {
    const float u = clamp01(t);
    const auto mix = [u](uint8_t a, uint8_t b) noexcept -> uint8_t {
        return clamp_u8(static_cast<int>(static_cast<float>(a) + (static_cast<float>(b) - static_cast<float>(a)) * u + 0.5f));
    };
    return pack_argb(
        mix(alpha(c0), alpha(c1)),
        mix(red(c0), red(c1)),
        mix(green(c0), green(c1)),
        mix(blue(c0), blue(c1))
    );
}

[[nodiscard]] constexpr uint32_t scale_rgb(uint32_t argb, float factor) noexcept {
    const float f = factor < 0.0f ? 0.0f : factor;
    return pack_argb(
        alpha(argb),
        clamp_u8(static_cast<int>(static_cast<float>(red(argb)) * f + 0.5f)),
        clamp_u8(static_cast<int>(static_cast<float>(green(argb)) * f + 0.5f)),
        clamp_u8(static_cast<int>(static_cast<float>(blue(argb)) * f + 0.5f))
    );
}

} // namespace color

/// Resolved geometry & spacing metrics for layout rendering.
struct LayoutMetrics {
    float panel_padding = 14.0f;
    float section_gap   = 10.0f;
    float item_gap      = 8.0f;
    float grid_gap      = 8.0f;
    float row_height    = 30.0f;
    float button_height = 32.0f;
    float header_height = 36.0f;
    float border_width  = 1.0f;
    float corner_radius = 10.0f;
    int   grid_columns  = 2;

    /// Computes a single grid cell width given the inner panel width.
    [[nodiscard]] constexpr float grid_cell_width(float inner_width) const noexcept {
        const int cols = grid_columns < 1 ? 1 : grid_columns;
        const float total_gaps = grid_gap * static_cast<float>(cols - 1);
        const float avail = inner_width - total_gaps;
        return avail > 0.0f ? (avail / static_cast<float>(cols)) : 0.0f;
    }
};

/// Resolved 32-bit ARGB color palette and DrawCommand color helpers.
/// All stored fields are canonical 0xAARRGGBB values.
struct ThemePalette {
    ThemeMode mode = ThemeMode::Glassmorphic;

    // Surface & panel backgrounds
    uint32_t panel_bg          = 0xBD101620u; // Main panel / modal backdrop
    uint32_t panel_elevated_bg = 0xCC172030u; // Nested card / elevated group
    uint32_t panel_header_bg   = 0xD9141C2Au; // Title bar / tab strip
    uint32_t obsidian_bg       = 0xEA14101Au; // Deep obsidian / recessed header
    uint32_t stone_surface     = 0xFF3A3A3Du; // Classic stone panel fill
    uint32_t backdrop_scrim    = 0x7A06080Du; // Full-screen dim behind modal

    // Borders & bevels
    uint32_t border_primary    = 0x4DFFFFFFu; // Outer border or specular rim
    uint32_t border_secondary  = 0x24FFFFFFu; // Inner divider / hairline
    uint32_t specular_top      = 0x59FFFFFFu; // Top-edge frosted glass highlight
    uint32_t specular_bottom   = 0x1A000000u; // Bottom-edge shadow rim
    uint32_t bevel_light       = 0xFFFFFFFFu; // Classic 3D top/left highlight
    uint32_t bevel_dark        = 0xFF373737u; // Classic 3D bottom/right shadow

    // Interactive controls (buttons & inventory-style slots)
    uint32_t button_bg         = 0x99202B3Cu;
    uint32_t button_hover      = 0xBF2A3A52u;
    uint32_t button_active     = 0xD91E4D6Bu;
    uint32_t button_disabled   = 0x66161B24u;
    uint32_t slot_bg           = 0xA6131A26u;
    uint32_t slot_hover        = 0xCC1E293Bu;
    uint32_t slot_selected     = 0xCC1C3D52u;
    uint32_t slot_border_light = 0x40FFFFFFu;
    uint32_t slot_border_dark  = 0x99080B10u;

    // Accents & highlights
    uint32_t accent_primary    = 0xFF66EEFFu; // Primary accent (customizable in Glassmorphic; MC green in Classic)
    uint32_t accent_secondary  = 0xFFFFAA00u; // Secondary highlight (gold in Classic; warm highlight in Glassmorphic)
    uint32_t accent_muted      = 0x3D66EEFFu; // Translucent accent pill/badge fill
    uint32_t highlight_green   = 0xFF55FF55u; // Classic MC §a green
    uint32_t highlight_gold    = 0xFFFFAA00u; // Classic MC §6 gold

    // Typography
    uint32_t text_primary      = 0xFFF3F7FCu;
    uint32_t text_secondary    = 0xFFA5B4C8u;
    uint32_t text_muted        = 0xFF6E7D91u;
    uint32_t text_on_accent    = 0xFF0A1018u;
    uint32_t text_shadow       = 0xAA000000u;

    // Semantic status colors
    uint32_t status_info       = 0xFF66EEFFu;
    uint32_t status_success    = 0xFF4ADE80u;
    uint32_t status_warning    = 0xFFFBBF24u;
    uint32_t status_error      = 0xFFF87171u;

    // ---- DrawCommand 32-bit ARGB / ABGR color helpers ----

    [[nodiscard]] constexpr uint32_t draw_color(uint32_t argb, ColorFormat fmt = ColorFormat::ARGB) const noexcept {
        return color::convert(argb, fmt);
    }

    [[nodiscard]] constexpr uint32_t argb(uint32_t c) const noexcept {
        return c;
    }

    [[nodiscard]] constexpr uint32_t abgr(uint32_t c) const noexcept {
        return color::argb_to_abgr(c);
    }

    [[nodiscard]] constexpr uint32_t panel_color(bool elevated = false, ColorFormat fmt = ColorFormat::ARGB) const noexcept {
        return draw_color(elevated ? panel_elevated_bg : panel_bg, fmt);
    }

    [[nodiscard]] constexpr uint32_t header_color(ColorFormat fmt = ColorFormat::ARGB) const noexcept {
        return draw_color(panel_header_bg, fmt);
    }

    [[nodiscard]] constexpr uint32_t border_color(bool secondary = false, ColorFormat fmt = ColorFormat::ARGB) const noexcept {
        return draw_color(secondary ? border_secondary : border_primary, fmt);
    }

    [[nodiscard]] constexpr uint32_t specular_border_color(bool top_edge = true, ColorFormat fmt = ColorFormat::ARGB) const noexcept {
        return draw_color(top_edge ? specular_top : specular_bottom, fmt);
    }

    [[nodiscard]] constexpr uint32_t bevel_color(bool light_edge, ColorFormat fmt = ColorFormat::ARGB) const noexcept {
        return draw_color(light_edge ? bevel_light : bevel_dark, fmt);
    }

    [[nodiscard]] constexpr uint32_t button_color(
        bool hovered,
        bool pressed,
        bool disabled = false,
        ColorFormat fmt = ColorFormat::ARGB
    ) const noexcept {
        if (disabled) return draw_color(button_disabled, fmt);
        if (pressed)  return draw_color(button_active, fmt);
        if (hovered)  return draw_color(button_hover, fmt);
        return draw_color(button_bg, fmt);
    }

    [[nodiscard]] constexpr uint32_t slot_color(
        bool hovered,
        bool selected = false,
        ColorFormat fmt = ColorFormat::ARGB
    ) const noexcept {
        if (selected) return draw_color(slot_selected, fmt);
        if (hovered)  return draw_color(slot_hover, fmt);
        return draw_color(slot_bg, fmt);
    }

    [[nodiscard]] constexpr uint32_t slot_border_color(bool light_edge, ColorFormat fmt = ColorFormat::ARGB) const noexcept {
        return draw_color(light_edge ? slot_border_light : slot_border_dark, fmt);
    }

    [[nodiscard]] constexpr uint32_t accent_color(bool secondary = false, ColorFormat fmt = ColorFormat::ARGB) const noexcept {
        return draw_color(secondary ? accent_secondary : accent_primary, fmt);
    }

    [[nodiscard]] constexpr uint32_t accent_fill_color(ColorFormat fmt = ColorFormat::ARGB) const noexcept {
        return draw_color(accent_muted, fmt);
    }

    [[nodiscard]] constexpr uint32_t highlight_color(bool gold = false, ColorFormat fmt = ColorFormat::ARGB) const noexcept {
        return draw_color(gold ? highlight_gold : highlight_green, fmt);
    }

    [[nodiscard]] constexpr uint32_t text_color(bool secondary = false, ColorFormat fmt = ColorFormat::ARGB) const noexcept {
        return draw_color(secondary ? text_secondary : text_primary, fmt);
    }

    [[nodiscard]] constexpr uint32_t status_color(StatusTone tone, ColorFormat fmt = ColorFormat::ARGB) const noexcept {
        switch (tone) {
            case StatusTone::Success: return draw_color(status_success, fmt);
            case StatusTone::Warning: return draw_color(status_warning, fmt);
            case StatusTone::Error:   return draw_color(status_error, fmt);
            case StatusTone::Info:
            default:                  return draw_color(status_info, fmt);
        }
    }
};

/// User-customizable theme and layout configuration for Citematica's UI.
struct UiThemeSettings {
    ThemeMode      mode                       = ThemeMode::Glassmorphic;
    PaddingDensity padding                    = PaddingDensity::Spacious;
    float          glass_opacity              = 0.74f;       // [0.20, 0.98] for Glassmorphic panels
    uint32_t       accent_color               = 0xFF66EEFFu; // ARGB custom accent (default cyan)
    float          corner_radius              = 10.0f;       // [0.0, 24.0] px in Glassmorphic (0 in Classic)
    int            grid_columns               = 2;           // [1, 6] columns for material/schematic grids
    float          ui_scale                   = 1.0f;        // [0.75, 1.75]
    bool           use_custom_accent_in_classic = false;     // Keep MC green/gold by default in Classic
    ColorFormat    color_format               = ColorFormat::ARGB;

    /// Preset: Minecraft Classic (beveled stone/obsidian, crisp pixel borders, green/gold).
    [[nodiscard]] static constexpr UiThemeSettings minecraft_classic() noexcept {
        UiThemeSettings s{};
        s.mode                       = ThemeMode::MinecraftClassic;
        s.padding                    = PaddingDensity::Compact;
        s.glass_opacity              = 0.94f;
        s.accent_color               = 0xFF55FF55u; // Classic MC §a green
        s.corner_radius              = 0.0f;
        s.grid_columns               = 2;
        s.ui_scale                   = 1.0f;
        s.use_custom_accent_in_classic = false;
        return s;
    }

    /// Preset: Glassmorphic (frosted dark-glass panels, specular border, rounded corners).
    [[nodiscard]] static constexpr UiThemeSettings glassmorphic(
        uint32_t custom_accent_argb = 0xFF66EEFFu,
        float opacity = 0.74f,
        float radius = 10.0f
    ) noexcept {
        UiThemeSettings s{};
        s.mode          = ThemeMode::Glassmorphic;
        s.padding       = PaddingDensity::Spacious;
        s.glass_opacity = opacity;
        s.accent_color  = custom_accent_argb;
        s.corner_radius = radius;
        s.grid_columns  = 2;
        s.ui_scale      = 1.0f;
        return s;
    }

    /// Returns a copy with all numeric customization fields clamped to safe UI bounds.
    [[nodiscard]] constexpr UiThemeSettings sanitized() const noexcept {
        UiThemeSettings out = *this;
        out.glass_opacity = std::clamp(glass_opacity, 0.20f, 0.98f);
        out.corner_radius = std::clamp(corner_radius, 0.0f, 24.0f);
        out.grid_columns  = std::clamp(grid_columns, 1, 6);
        out.ui_scale      = std::clamp(ui_scale, 0.75f, 1.75f);
        // Ensure custom accent is always opaque enough to read clearly.
        if (color::alpha(out.accent_color) < 0xCCu) {
            out.accent_color = color::with_alpha(out.accent_color, 0xFFu);
        }
        return out;
    }

    /// Resolves spacing, rounding, and grid column metrics for the active mode & density.
    [[nodiscard]] constexpr LayoutMetrics resolve_metrics() const noexcept {
        const UiThemeSettings s = sanitized();
        const bool compact = (s.padding == PaddingDensity::Compact);
        const bool classic = (s.mode == ThemeMode::MinecraftClassic);

        LayoutMetrics m{};
        m.panel_padding = (compact ? 8.0f : 16.0f) * s.ui_scale;
        m.section_gap   = (compact ? 6.0f : 12.0f) * s.ui_scale;
        m.item_gap      = (compact ? 4.0f : 8.0f)  * s.ui_scale;
        m.grid_gap      = (compact ? 4.0f : 10.0f) * s.ui_scale;
        m.row_height    = (compact ? 24.0f : 32.0f) * s.ui_scale;
        m.button_height = (compact ? 26.0f : 34.0f) * s.ui_scale;
        m.header_height = (compact ? 28.0f : 38.0f) * s.ui_scale;
        m.border_width  = (classic ? 2.0f : 1.0f) * s.ui_scale;
        m.corner_radius = classic ? 0.0f : (s.corner_radius * s.ui_scale);
        m.grid_columns  = s.grid_columns;
        return m;
    }

    /// Builds the full ThemePalette for the active mode and user customization.
    [[nodiscard]] constexpr ThemePalette build_palette() const noexcept {
        const UiThemeSettings s = sanitized();
        if (s.mode == ThemeMode::MinecraftClassic) {
            return build_classic_palette(s);
        }
        return build_glassmorphic_palette(s);
    }

    /// Convenience helper: resolves a palette and converts a single ARGB color using `color_format`.
    [[nodiscard]] constexpr uint32_t format_color(uint32_t argb) const noexcept {
        return color::convert(argb, color_format);
    }

    [[nodiscard]] constexpr std::string_view mode_name() const noexcept {
        return mode == ThemeMode::MinecraftClassic ? "Minecraft Classic" : "Glassmorphic";
    }

    [[nodiscard]] constexpr std::string_view padding_name() const noexcept {
        return padding == PaddingDensity::Compact ? "Compact" : "Spacious";
    }

private:
    [[nodiscard]] static constexpr ThemePalette build_classic_palette(const UiThemeSettings& s) noexcept {
        ThemePalette p{};
        p.mode = ThemeMode::MinecraftClassic;

        // Classic Minecraft GUI stone & obsidian tones
        p.panel_bg          = 0xF2262629u; // Dark stone/slate container
        p.panel_elevated_bg = 0xFF3A3A3Eu; // Raised MC stone panel (#3A3A3E)
        p.panel_header_bg   = 0xFF1A1424u; // Obsidian-tinted header bar
        p.obsidian_bg       = 0xFF140F1Cu; // Deep obsidian
        p.stone_surface     = 0xFFC6C6C6u; // Classic light-stone reference
        p.backdrop_scrim    = 0x9908080Au;

        // Crisp pixel borders & 3D bevels
        p.border_primary    = 0xFF000000u; // Crisp 1-2px black pixel outline
        p.border_secondary  = 0xFF555555u; // Inner stone divider
        p.specular_top      = 0xFFFFFFFFu; // Crisp top/left pixel highlight
        p.specular_bottom   = 0xFF373737u; // Crisp bottom/right pixel shadow
        p.bevel_light       = 0xFFFFFFFFu;
        p.bevel_dark        = 0xFF373737u;

        // Classic MC buttons & inventory slots
        p.button_bg         = 0xFF6E6E72u; // Classic stone button
        p.button_hover      = 0xFF5B6E4Cu; // Subtle emerald-tinted hover
        p.button_active     = 0xFF3E5E34u; // Pressed green-stone
        p.button_disabled   = 0xFF323236u;
        p.slot_bg           = 0xFF1E1E22u; // Recessed inventory slot
        p.slot_hover        = 0xFF2E382Eu; // Slot hover highlight
        p.slot_selected     = 0xFF3A4E2Cu; // Selected slot with emerald tint
        p.slot_border_light = 0xFFFFFFFFu; // Bottom/right slot bevel
        p.slot_border_dark  = 0xFF111111u; // Top/left recessed slot shadow

        // Green & gold highlights
        p.highlight_green   = 0xFF55FF55u; // MC §a
        p.highlight_gold    = 0xFFFFAA00u; // MC §6
        p.accent_primary    = s.use_custom_accent_in_classic ? s.accent_color : 0xFF55FF55u;
        p.accent_secondary  = 0xFFFFAA00u;
        p.accent_muted      = color::with_alpha(p.accent_primary, 0x38u);

        // Classic MC text & shadow
        p.text_primary      = 0xFFFFFFFFu; // MC §f
        p.text_secondary    = 0xFFAAAAAAu; // MC §7
        p.text_muted        = 0xFF707070u; // MC §8
        p.text_on_accent    = 0xFF101810u;
        p.text_shadow       = 0xFF181818u;

        // Classic MC semantic status
        p.status_info       = 0xFF55FFFFu; // MC §b
        p.status_success    = 0xFF55FF55u; // MC §a
        p.status_warning    = 0xFFFFAA00u; // MC §6
        p.status_error      = 0xFFFF5555u; // MC §c
        return p;
    }

    [[nodiscard]] static constexpr ThemePalette build_glassmorphic_palette(const UiThemeSettings& s) noexcept {
        ThemePalette p{};
        p.mode = ThemeMode::Glassmorphic;

        const float op = s.glass_opacity;
        const uint32_t accent = s.accent_color;

        // Frosted dark-glass surfaces modulated by glass_opacity
        p.panel_bg          = color::with_alpha_f(0x000E141Eu, op);
        p.panel_elevated_bg = color::with_alpha_f(0x00172132u, color::clamp01(op + 0.08f));
        p.panel_header_bg   = color::with_alpha_f(0x00131C2Au, color::clamp01(op + 0.14f));
        p.obsidian_bg       = color::with_alpha_f(0x00090D14u, color::clamp01(op + 0.16f));
        p.stone_surface     = color::with_alpha_f(0x001F2937u, op);
        p.backdrop_scrim    = color::with_alpha_f(0x0004070Cu, color::clamp01(op * 0.55f));

        // Subtle specular highlight borders
        p.border_primary    = 0x38FFFFFFu; // Soft frosted rim
        p.border_secondary  = 0x1AFFFFFFu; // Hairline inner separator
        p.specular_top      = 0x52FFFFFFu; // Top specular catch-light
        p.specular_bottom   = 0x1F000000u; // Subtle bottom depth
        p.bevel_light       = 0x3DFFFFFFu;
        p.bevel_dark        = 0x29000000u;

        // Translucent glass buttons & slots tinted with custom accent
        p.button_bg         = color::with_alpha_f(0x001D283Au, color::clamp01(op * 0.85f));
        p.button_hover      = color::lerp(p.button_bg, color::with_alpha(accent, 0xD8u), 0.24f);
        p.button_active     = color::lerp(p.button_bg, color::with_alpha(accent, 0xEBu), 0.42f);
        p.button_disabled   = color::with_alpha_f(0x00121824u, color::clamp01(op * 0.55f));

        p.slot_bg           = color::with_alpha_f(0x00111824u, color::clamp01(op * 0.90f));
        p.slot_hover        = color::lerp(p.slot_bg, color::with_alpha(accent, 0xD8u), 0.18f);
        p.slot_selected     = color::lerp(p.slot_bg, color::with_alpha(accent, 0xE6u), 0.34f);
        p.slot_border_light = 0x30FFFFFFu;
        p.slot_border_dark  = 0x5904070Cu;

        // Accent & highlights
        p.accent_primary    = accent;
        p.accent_secondary  = color::lerp(accent, 0xFFFFFFFFu, 0.35f);
        p.accent_muted      = color::with_alpha(accent, 0x36u);
        p.highlight_green   = 0xFF4ADE80u;
        p.highlight_gold    = 0xFFFBBF24u;

        // Crisp high-contrast typography on dark glass
        p.text_primary      = 0xFFF4F8FCu;
        p.text_secondary    = 0xFFA7B6CBu;
        p.text_muted        = 0xFF6B7B90u;
        p.text_on_accent    = 0xFF081018u;
        p.text_shadow       = 0x88000000u;

        // Modern semantic status
        p.status_info       = accent;
        p.status_success    = 0xFF4ADE80u;
        p.status_warning    = 0xFFFBBF24u;
        p.status_error      = 0xFFF87171u;
        return p;
    }
};

} // namespace citematica::ui

// Mirror into namespace litematica::ui for seamless integration with existing litematica_mod headers.
namespace litematica::ui {
using namespace citematica::ui;
} // namespace litematica::ui
