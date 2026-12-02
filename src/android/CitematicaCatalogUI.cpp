#include "CitematicaCatalogUI.hpp"
#include <algorithm>
#include <cmath>

namespace citematica::ui {

namespace {

void addRectFilled(std::vector<pl::modmenu::DrawCommand>& out,
                   float x, float y, float w, float h, uint32_t color) {
    pl::modmenu::DrawCommand c{};
    c.type = pl::modmenu::DrawCommandType::RectFilled;
    c.x = x; c.y = y; c.w = w; c.h = h;
    c.color = color;
    out.push_back(c);
}

void addRectBorder(std::vector<pl::modmenu::DrawCommand>& out,
                   float x, float y, float w, float h, uint32_t color, float thickness = 2.0f) {
    pl::modmenu::DrawCommand c{};
    c.type = pl::modmenu::DrawCommandType::Rect;
    c.x = x; c.y = y; c.w = w; c.h = h;
    c.size = thickness;
    c.color = color;
    out.push_back(c);
}

void addText(std::vector<pl::modmenu::DrawCommand>& out,
             float x, float y, float size, uint32_t color, std::string text) {
    pl::modmenu::DrawCommand c{};
    c.type = pl::modmenu::DrawCommandType::Text;
    c.x = x; c.y = y; c.size = size;
    c.color = color;
    c.text = std::move(text);
    out.push_back(c);
}

void addPanel(std::vector<pl::modmenu::DrawCommand>& out,
              const UiThemeSettings& theme,
              const ThemePalette& pal,
              float x, float y, float w, float h) {
    addRectFilled(out, x, y, w, h, pal.argb(pal.panel_bg));
    if (theme.mode == ThemeMode::MinecraftClassic) {
        addRectBorder(out, x, y, w, h, pal.argb(pal.border_primary), 2.0f);
        addRectFilled(out, x + 2, y + 2, w - 4, 2.0f, pal.argb(pal.bevel_light));
        addRectFilled(out, x + 2, y + 2, 2.0f, h - 4, pal.argb(pal.bevel_light));
        addRectFilled(out, x + 2, y + h - 4, w - 4, 2.0f, pal.argb(pal.bevel_dark));
        addRectFilled(out, x + w - 4, y + 2, 2.0f, h - 4, pal.argb(pal.bevel_dark));
    } else {
        addRectBorder(out, x, y, w, h, pal.argb(pal.border_primary), 1.5f);
        addRectFilled(out, x + 4, y + 1, w - 8, 1.5f, pal.argb(pal.specular_top));
    }
}

} // namespace

void CatalogOverlay::setEntries(std::vector<litematica::CatalogEntry> entries) {
    manager_.setEntries(std::move(entries));
    page_ = 0;
}

std::vector<pl::modmenu::DrawCommand> CatalogOverlay::buildDrawCommands(float surfaceW, float surfaceH) {
    hit_targets_.clear();
    std::vector<pl::modmenu::DrawCommand> cmds;
    if (!open_) return cmds;

    const auto s = theme_.sanitized();
    const auto pal = theme_.build_palette();
    const auto metrics = theme_.resolve_metrics();

    const float panelW = std::min(surfaceW - 40.0f, 820.0f);
    const float panelH = std::min(surfaceH - 40.0f, 520.0f);
    const float px = (surfaceW - panelW) * 0.5f;
    const float py = (surfaceH - panelH) * 0.5f;

    addRectFilled(cmds, 0, 0, surfaceW, surfaceH, pal.argb(pal.backdrop_scrim));
    addPanel(cmds, s, pal, px, py, panelW, panelH);

    // Header bar
    const float headerH = 44.0f;
    addRectFilled(cmds, px + 4, py + 4, panelW - 8, headerH, pal.argb(pal.panel_header_bg));
    addText(cmds, px + 16, py + 30, 18.0f, pal.argb(pal.highlight_gold), "Citematica Catalog");
    addText(cmds, px + 195, py + 30, 12.0f, pal.argb(pal.text_muted), status_text_);

    // Header buttons: [Refresh] [UI Settings] [X]
    const float btnH = 28.0f;
    const float btnY = py + 12.0f;

    RectHit closeRect{px + panelW - 42.0f, btnY, 30.0f, btnH};
    addRectFilled(cmds, closeRect.x, closeRect.y, closeRect.w, closeRect.h, pal.argb(pal.status_error));
    addText(cmds, closeRect.x + 10, closeRect.y + 19, 14.0f, pal.argb(pal.text_primary), "X");
    hit_targets_.push_back({closeRect, [this]() { open_ = false; }});

    RectHit gearRect{px + panelW - 134.0f, btnY, 84.0f, btnH};
    uint32_t gearBg = settings_open_ ? pal.argb(pal.button_active) : pal.argb(pal.button_bg);
    addRectFilled(cmds, gearRect.x, gearRect.y, gearRect.w, gearRect.h, gearBg);
    addRectBorder(cmds, gearRect.x, gearRect.y, gearRect.w, gearRect.h, pal.argb(pal.border_primary), 1.5f);
    addText(cmds, gearRect.x + 12, gearRect.y + 19, 13.0f, pal.argb(pal.text_primary),
            settings_open_ ? "Back" : "UI Settings");
    hit_targets_.push_back({gearRect, [this]() { settings_open_ = !settings_open_; }});

    RectHit refRect{px + panelW - 222.0f, btnY, 80.0f, btnH};
    addRectFilled(cmds, refRect.x, refRect.y, refRect.w, refRect.h, pal.argb(pal.button_bg));
    addRectBorder(cmds, refRect.x, refRect.y, refRect.w, refRect.h, pal.argb(pal.border_primary), 1.5f);
    addText(cmds, refRect.x + 14, refRect.y + 19, 13.0f, pal.argb(pal.text_primary), "Refresh");
    hit_targets_.push_back({refRect, [this]() {
        if (on_refresh_) on_refresh_(active_category_);
    }});

    float bodyY = py + headerH + 12.0f;
    float bodyH = panelH - headerH - 20.0f;

    if (settings_open_) {
        float sx = px + 20.0f;
        float sy = bodyY + 8.0f;
        addText(cmds, sx, sy + 14, 15.0f, pal.argb(pal.highlight_green),
                "Customize Catalog UI (Minecraft Classic & Glassmorphic)");
        sy += 34.0f;

        auto addSettingRow = [&](const std::string& label, const std::string& valText,
                                 std::function<void()> onPrev, std::function<void()> onNext) {
            addRectFilled(cmds, sx, sy, panelW - 40.0f, 38.0f, pal.argb(pal.slot_bg));
            addRectBorder(cmds, sx, sy, panelW - 40.0f, 38.0f, pal.argb(pal.slot_border_light), 1.0f);
            addText(cmds, sx + 12, sy + 24, 14.0f, pal.argb(pal.text_primary), label);

            RectHit prevR{px + panelW - 220.0f, sy + 5.0f, 32.0f, 28.0f};
            addRectFilled(cmds, prevR.x, prevR.y, prevR.w, prevR.h, pal.argb(pal.button_bg));
            addText(cmds, prevR.x + 11, prevR.y + 19, 14.0f, pal.argb(pal.text_primary), "<");
            hit_targets_.push_back({prevR, std::move(onPrev)});

            addText(cmds, px + panelW - 178.0f, sy + 24, 13.0f, pal.argb(pal.highlight_gold), valText);

            RectHit nextR{px + panelW - 64.0f, sy + 5.0f, 32.0f, 28.0f};
            addRectFilled(cmds, nextR.x, nextR.y, nextR.w, nextR.h, pal.argb(pal.button_bg));
            addText(cmds, nextR.x + 11, nextR.y + 19, 14.0f, pal.argb(pal.text_primary), ">");
            hit_targets_.push_back({nextR, std::move(onNext)});

            sy += 46.0f;
        };

        auto notify = [this]() {
            if (on_settings_changed_) on_settings_changed_(theme_);
        };

        addSettingRow("UI Theme Mode",
                      s.mode == ThemeMode::Glassmorphic ? "Glassmorphic" : "Minecraft Classic",
                      [this, notify]() { theme_.mode = ThemeMode::MinecraftClassic; notify(); },
                      [this, notify]() { theme_.mode = ThemeMode::Glassmorphic; notify(); });

        int opPct = static_cast<int>(std::round(s.glass_opacity * 100.0f));
        addSettingRow("Glass Opacity", std::to_string(opPct) + "%",
                      [this, notify]() { theme_.glass_opacity = std::max(0.25f, theme_.glass_opacity - 0.1f); notify(); },
                      [this, notify]() { theme_.glass_opacity = std::min(0.95f, theme_.glass_opacity + 0.1f); notify(); });

        addSettingRow("Panel Padding",
                      s.padding == PaddingDensity::Compact ? "Compact" : "Spacious",
                      [this, notify]() { theme_.padding = PaddingDensity::Compact; notify(); },
                      [this, notify]() { theme_.padding = PaddingDensity::Spacious; notify(); });

        addSettingRow("Grid Columns", std::to_string(s.grid_columns) + " Cols",
                      [this, notify]() { theme_.grid_columns = std::max(1, theme_.grid_columns - 1); notify(); },
                      [this, notify]() { theme_.grid_columns = std::min(4, theme_.grid_columns + 1); notify(); });

        addSettingRow("Corner Radius", std::to_string(static_cast<int>(s.corner_radius)) + "px",
                      [this, notify]() { theme_.corner_radius = std::max(0.0f, theme_.corner_radius - 4.0f); notify(); },
                      [this, notify]() { theme_.corner_radius = std::min(20.0f, theme_.corner_radius + 4.0f); notify(); });

        return cmds;
    }

    // Category Tabs Bar
    float tabX = px + 12.0f;
    const float tabY = bodyY;
    const float tabH = 28.0f;
    for (auto cat : litematica::allCatalogCategories()) {
        std::string label(litematica::categoryToString(cat));
        float tabW = std::max(58.0f, static_cast<float>(label.size()) * 8.5f + 18.0f);
        if (tabX + tabW > px + panelW - 12.0f) break;

        bool active = (cat == active_category_);
        RectHit r{tabX, tabY, tabW, tabH};
        addRectFilled(cmds, r.x, r.y, r.w, r.h, active ? pal.argb(pal.button_active) : pal.argb(pal.button_bg));
        addRectBorder(cmds, r.x, r.y, r.w, r.h,
                      active ? pal.argb(pal.highlight_green) : pal.argb(pal.border_primary), 1.5f);
        addText(cmds, r.x + 9, r.y + 19, 12.0f,
                active ? pal.argb(pal.highlight_gold) : pal.argb(pal.text_primary), label);
        hit_targets_.push_back({r, [this, cat]() {
            active_category_ = cat;
            page_ = 0;
            if (on_refresh_) on_refresh_(cat);
        }});
        tabX += tabW + 6.0f;
    }

    // Filtered Catalog Grid
    litematica::CatalogFilter filter;
    filter.category = active_category_;
    auto items = manager_.query(filter);

    const float gridX = px + 14.0f;
    const float gridY = tabY + tabH + 12.0f;
    const float gridW = panelW - 28.0f;
    const float gridH = bodyH - tabH - 48.0f;
    const int cols = std::clamp(s.grid_columns, 1, 4);
    const int rows = 2;
    const int perPage = cols * rows;
    const float gap = metrics.grid_gap;
    const float cardW = (gridW - gap * static_cast<float>(cols - 1)) / static_cast<float>(cols);
    const float cardH = (gridH - gap) / static_cast<float>(rows);

    const int startIdx = page_ * perPage;
    for (int i = 0; i < perPage && (startIdx + i) < static_cast<int>(items.size()); ++i) {
        const litematica::CatalogEntry entry = *items[static_cast<size_t>(startIdx + i)];
        int r = i / cols;
        int c = i % cols;
        float cx = gridX + static_cast<float>(c) * (cardW + gap);
        float cy = gridY + static_cast<float>(r) * (cardH + gap);

        addRectFilled(cmds, cx, cy, cardW, cardH, pal.argb(pal.slot_bg));
        addRectBorder(cmds, cx, cy, cardW, cardH, pal.argb(pal.slot_border_light), 1.5f);

        addText(cmds, cx + 10, cy + 22, 14.0f, pal.argb(pal.text_primary), entry.title);
        addText(cmds, cx + 10, cy + 40, 11.0f, pal.argb(pal.text_muted),
                "by " + entry.author + " | " + std::string(litematica::categoryToString(entry.category)));
        addText(cmds, cx + 10, cy + 56, 11.0f, pal.argb(pal.highlight_gold),
                entry.dimensions.toString() + " (" + std::to_string(entry.block_count) + " blocks)");

        RectHit loadBtn{cx + 10, cy + cardH - 34.0f, cardW - 20.0f, 24.0f};
        addRectFilled(cmds, loadBtn.x, loadBtn.y, loadBtn.w, loadBtn.h, pal.argb(pal.button_active));
        addRectBorder(cmds, loadBtn.x, loadBtn.y, loadBtn.w, loadBtn.h, pal.argb(pal.highlight_green), 1.0f);
        addText(cmds, loadBtn.x + 12, loadBtn.y + 16, 12.0f, pal.argb(pal.text_primary),
                entry.is_builtin ? "Load Blueprint" : "Fetch / Load");
        hit_targets_.push_back({loadBtn, [this, entry]() {
            if (on_select_) on_select_(entry);
        }});
    }

    // Pagination footer
    const int totalPages = std::max(1, static_cast<int>((items.size() + perPage - 1) / perPage));
    const float footY = py + panelH - 34.0f;
    RectHit prevP{px + 14.0f, footY, 70.0f, 24.0f};
    addRectFilled(cmds, prevP.x, prevP.y, prevP.w, prevP.h, pal.argb(pal.button_bg));
    addText(cmds, prevP.x + 16, prevP.y + 16, 12.0f, pal.argb(pal.text_primary), "< Prev");
    hit_targets_.push_back({prevP, [this]() { if (page_ > 0) --page_; }});

    addText(cmds, px + panelW * 0.5f - 30.0f, footY + 16, 12.0f, pal.argb(pal.text_muted),
            "Page " + std::to_string(page_ + 1) + "/" + std::to_string(totalPages));

    RectHit nextP{px + panelW - 84.0f, footY, 70.0f, 24.0f};
    addRectFilled(cmds, nextP.x, nextP.y, nextP.w, nextP.h, pal.argb(pal.button_bg));
    addText(cmds, nextP.x + 16, nextP.y + 16, 12.0f, pal.argb(pal.text_primary), "Next >");
    hit_targets_.push_back({nextP, [this, totalPages]() { if (page_ + 1 < totalPages) ++page_; }});

    return cmds;
}

bool CatalogOverlay::handleTouch(int action, float x, float y, float, float) {
    if (!open_) return false;
    if (action == 1) {
        for (const auto& ht : hit_targets_) {
            if (ht.rect.contains(x, y)) {
                if (ht.action) ht.action();
                return true;
            }
        }
    }
    return true;
}

} // namespace citematica::ui
