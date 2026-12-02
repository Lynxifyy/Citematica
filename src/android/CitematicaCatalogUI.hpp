#pragma once

#include "catalog_types.hpp"
#include "citematica_theme.hpp"
#include <pl/ModMenu.hpp>
#include <functional>
#include <string>
#include <vector>

namespace citematica::ui {

struct RectHit {
    float x = 0, y = 0, w = 0, h = 0;
    bool contains(float px, float py) const {
        return px >= x && px <= (x + w) && py >= y && py <= (y + h);
    }
};

class CatalogOverlay {
public:
    using SelectEntryCallback = std::function<void(const litematica::CatalogEntry&)>;
    using RefreshCallback = std::function<void(litematica::CatalogCategory)>;
    using SettingsChangedCallback = std::function<void(const UiThemeSettings&)>;

    bool isOpen() const { return open_; }
    void setOpen(bool open) { open_ = open; }
    void toggleOpen() { open_ = !open_; }

    bool isSettingsOpen() const { return settings_open_; }
    void setSettingsOpen(bool open) { settings_open_ = open; }

    litematica::CatalogCategory activeCategory() const { return active_category_; }
    void setEntries(std::vector<litematica::CatalogEntry> entries);
    void setStatusText(std::string status) { status_text_ = std::move(status); }

    UiThemeSettings& theme() { return theme_; }
    const UiThemeSettings& theme() const { return theme_; }

    void setOnSelectEntry(SelectEntryCallback cb) { on_select_ = std::move(cb); }
    void setOnRefresh(RefreshCallback cb) { on_refresh_ = std::move(cb); }
    void setOnSettingsChanged(SettingsChangedCallback cb) { on_settings_changed_ = std::move(cb); }

    // Builds pl::modmenu::DrawCommand list for the Minecraft Classic or Glassmorphic catalog UI.
    std::vector<pl::modmenu::DrawCommand> buildDrawCommands(float surfaceW, float surfaceH);

    // Handles touch down/up inside the catalog overlay. Returns true if the touch was consumed.
    bool handleTouch(int action, float x, float y, float surfaceW, float surfaceH);

private:
    struct HitTarget {
        RectHit rect;
        std::function<void()> action;
    };

    bool open_ = false;
    bool settings_open_ = false;
    int page_ = 0;
    litematica::CatalogCategory active_category_ = litematica::CatalogCategory::All;
    litematica::CatalogManager manager_;
    UiThemeSettings theme_ = UiThemeSettings::minecraft_classic();
    std::string status_text_ = "MineSchematic.com + Offline Starters";
    std::vector<HitTarget> hit_targets_;

    SelectEntryCallback on_select_;
    RefreshCallback on_refresh_;
    SettingsChangedCallback on_settings_changed_;
};

} // namespace citematica::ui
