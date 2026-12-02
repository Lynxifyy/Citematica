#include "LitematicaConfig.hpp"
#include "GhostRenderer.hpp"
#include "CitematicaCatalogUI.hpp"
#include "catalog_parser.hpp"
#include "litematic_loader.hpp"
#include "schematic_placement.hpp"
#include "starter_schematics.hpp"
#include "bedrock_offsets_1_26_60.hpp"

#include <pl/Config.hpp>
#include <pl/Input.hpp>
#include <pl/Logger.hpp>
#include <pl/Mod.hpp>
#include <pl/ModMenu.hpp>
#include <pl/Platform.hpp>
#include <pl/Render.hpp>

#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr const char* kModId = "citematica";
constexpr const char* kModuleId = "citematica.main";

class CitematicaMod {
public:
    static CitematicaMod& instance() {
        static CitematicaMod s_instance;
        return s_instance;
    }

    bool load(pl::mod::ModContext& ctx) {
        logger_ = &ctx.logger();
        cache_ = std::make_unique<litematica::CatalogCache>(ctx.dataDir() / "catalog_cache");

        config_ = std::make_unique<pl::config::ConfigFile<litematica::LitematicaConfig>>(
            litematica::LitematicaConfig{},
            ctx.configDir() / "config.json",
            ctx.configDir() / "config.schema.json");
        config_->load();
        config_->writeSchema();

        syncConfigToPlacement();
        syncConfigToTheme();

        if (!config_->value().last_schematic_path.empty()) {
            loadSchematicFile(config_->value().last_schematic_path);
        }

        catalog_ui_.setOnSelectEntry([this](const litematica::CatalogEntry& entry) {
            onCatalogEntrySelected(entry);
        });
        catalog_ui_.setOnRefresh([this](litematica::CatalogCategory cat) {
            fetchCatalogAsync(cat);
        });
        catalog_ui_.setOnSettingsChanged([this](const citematica::ui::UiThemeSettings& s) {
            auto& cfg = config_->value();
            cfg.ui_theme_mode = (s.mode == citematica::ui::ThemeMode::Glassmorphic) ? 1 : 0;
            cfg.ui_glass_opacity = s.glass_opacity;
            cfg.ui_corner_radius = s.corner_radius;
            cfg.ui_padding_compact = (s.padding == citematica::ui::PaddingDensity::Compact);
            cfg.ui_grid_columns = s.grid_columns;
            config_->save();
            updateHud();
        });

        registerMenu();
        registerButtons();
        registerCallbacks();

        logger_->info("Citematica loaded (Bedrock {})", litematica::offsets_1_26_60_4::kTargetVersion);
        return true;
    }

    bool enable() {
        enabled_ = config_ && config_->value().enabled;
        updateHud();
        return true;
    }

    bool disable() {
        enabled_ = false;
        catalog_ui_.setOpen(false);
        pl::modmenu::submitDrawCommands(kModuleId, {});
        return true;
    }

    bool unload() {
        pl::render::UnregisterRenderCallbacks(false);
        pl::modmenu::unregisterButton("citematica.catalog");
        pl::modmenu::unregisterButton("citematica.load");
        pl::modmenu::unregisterButton("citematica.layer_up");
        pl::modmenu::unregisterButton("citematica.layer_down");
        pl::modmenu::unregisterModule(kModuleId);
        renderer_.shutdown();
        return true;
    }

    void onToggle(bool enabled) {
        enabled_ = enabled;
        config_->value().enabled = enabled;
        config_->save();
        if (!enabled) catalog_ui_.setOpen(false);
        updateHud();
    }

    void onConfigChanged(std::string_view key, std::string_view val) {
        auto& cfg = config_->value();
        if (key == "ghost_alpha") cfg.ghost_alpha = std::stof(std::string(val));
        else if (key == "render_wireframe") cfg.render_wireframe = (val == "true" || val == "1");
        else if (key == "active_layer_y") cfg.active_layer_y = std::stoi(std::string(val));
        else if (key == "layer_mode") {
            if (val == "Single") cfg.layer_mode = 1;
            else if (val == "Below") cfg.layer_mode = 2;
            else if (val == "Above") cfg.layer_mode = 3;
            else cfg.layer_mode = 0;
        } else if (key == "render_distance") cfg.render_distance = std::stoi(std::string(val));
        else if (key == "ui_theme_mode") cfg.ui_theme_mode = (val == "Glassmorphic") ? 1 : 0;
        else if (key == "ui_glass_opacity") cfg.ui_glass_opacity = std::stof(std::string(val));
        config_->save();
        syncConfigToPlacement();
        syncConfigToTheme();
        updateHud();
    }

    void openSchematicPicker() {
        pl::input::openDocument("*/*", [](const pl::input::DocumentResult& result) {
            if (!result.success || result.path.empty()) return;
            instance().loadSchematicFile(result.path);
        });
    }

    void toggleCatalog() {
        std::lock_guard<std::mutex> lock(mutex_);
        catalog_ui_.toggleOpen();
        if (catalog_ui_.isOpen()) {
            fetchCatalogLocked(catalog_ui_.activeCategory());
        }
        updateHudLocked();
    }

    void stepLayer(int delta) {
        std::lock_guard<std::mutex> lock(mutex_);
        config_->value().active_layer_y += delta;
        placement_.active_layer_y = config_->value().active_layer_y;
        config_->save();
        updateHudLocked();
    }

private:
    void syncConfigToPlacement() {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto& cfg = config_->value();
        placement_.origin = {cfg.origin_x, cfg.origin_y, cfg.origin_z};
        placement_.active_layer_y = cfg.active_layer_y;
        placement_.layer_mode = static_cast<litematica::LayerMode>(cfg.layer_mode);
        placement_.rotation = static_cast<litematica::Rotation>((cfg.rotation / 90) & 3);
        placement_.visible = cfg.render_ghost_blocks;
    }

    void syncConfigToTheme() {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto& cfg = config_->value();
        auto& t = catalog_ui_.theme();
        t.mode = (cfg.ui_theme_mode == 1)
            ? citematica::ui::ThemeMode::Glassmorphic
            : citematica::ui::ThemeMode::MinecraftClassic;
        t.glass_opacity = cfg.ui_glass_opacity;
        t.corner_radius = cfg.ui_corner_radius;
        t.padding = cfg.ui_padding_compact
            ? citematica::ui::PaddingDensity::Compact
            : citematica::ui::PaddingDensity::Spacious;
        t.grid_columns = cfg.ui_grid_columns;
    }

    void loadSchematicObject(litematica::Schematic schem) {
        std::lock_guard<std::mutex> lock(mutex_);
        float playerPos[3]{};
        if (pl::render::ReadLocalPlayerPosition(playerPos)) {
            config_->value().origin_x = static_cast<int>(playerPos[0]);
            config_->value().origin_y = static_cast<int>(playerPos[1]);
            config_->value().origin_z = static_cast<int>(playerPos[2]);
            config_->value().active_layer_y = static_cast<int>(playerPos[1]);
        }
        config_->save();
        placement_.setSchematic(std::move(schem));
        placement_.origin = {config_->value().origin_x, config_->value().origin_y, config_->value().origin_z};
        placement_.active_layer_y = config_->value().active_layer_y;
        catalog_ui_.setOpen(false);
        updateHudLocked();
    }

    void loadSchematicFile(const std::string& path) {
        litematica::Schematic schem;
        std::string err;
        if (!litematica::SchematicLoader::loadFromFile(path, schem, err)) {
            if (logger_) logger_->warn("Failed to load schematic {}: {}", path, err);
            return;
        }
        config_->value().last_schematic_path = path;
        loadSchematicObject(std::move(schem));
    }

    void onCatalogEntrySelected(const litematica::CatalogEntry& entry) {
        if (entry.id == "starter-oak-house") {
            loadSchematicObject(litematica::buildStarterHouseSchematic());
            return;
        }
        if (entry.id == "starter-watchtower") {
            loadSchematicObject(litematica::buildWatchtowerSchematic());
            return;
        }

        // Attempt direct download via SweetLoader's HTTP bridge; if Cloudflare Turnstile
        // gates /download?format=litematic, inform the user in the status bar to use Schem picker.
        const std::string dlUrl = !entry.download_url.empty()
            ? entry.download_url
            : (entry.page_url + "/download?format=litematic");

        std::thread([this, dlUrl, title = entry.title]() {
            auto resp = pl::platform::httpGet(dlUrl, 8000);
            if (resp.ok() && resp.body.size() > 16) {
                litematica::Schematic schem;
                std::string err;
                if (litematica::SchematicLoader::loadFromMemory(
                        reinterpret_cast<const uint8_t*>(resp.body.data()),
                        resp.body.size(), title + ".litematic", schem, err)) {
                    loadSchematicObject(std::move(schem));
                    return;
                }
            }
            std::lock_guard<std::mutex> lock(mutex_);
            catalog_ui_.setStatusText("Browser verify needed for " + title + " -> use Schem");
            updateHudLocked();
        }).detach();
    }

    void fetchCatalogAsync(litematica::CatalogCategory cat) {
        std::lock_guard<std::mutex> lock(mutex_);
        fetchCatalogLocked(cat);
    }

    void fetchCatalogLocked(litematica::CatalogCategory cat) {
        std::string url = "https://mineschematic.com/browse";
        switch (cat) {
            case litematica::CatalogCategory::Houses:   url = "https://mineschematic.com/c/houses"; break;
            case litematica::CatalogCategory::Redstone: url = "https://mineschematic.com/browse?category=redstone"; break;
            case litematica::CatalogCategory::Farms:    url = "https://mineschematic.com/browse?category=farms"; break;
            case litematica::CatalogCategory::Medieval: url = "https://mineschematic.com/c/houses/castles"; break;
            case litematica::CatalogCategory::Statues:  url = "https://mineschematic.com/c/decoration/statues"; break;
            default: break;
        }
        catalog_ui_.setStatusText("Fetching mineschematic.com...");

        std::thread([this, url, cat]() {
            auto resp = pl::platform::httpGet(url, 8000);
            if (!resp.ok() || resp.body.empty()) {
                std::lock_guard<std::mutex> lock(mutex_);
                catalog_ui_.setStatusText("Offline mode (built-in starters ready)");
                updateHudLocked();
                return;
            }
            auto parsed = litematica::CatalogParser::parseResponse(resp.body, "https://mineschematic.com");
            if (parsed.entries.empty()) {
                std::lock_guard<std::mutex> lock(mutex_);
                catalog_ui_.setStatusText("Showing offline starters (site JS-rendered)");
                updateHudLocked();
                return;
            }
            // Prepend offline starters so beginner houses are always at the top
            auto combined = litematica::builtInStarterCatalog();
            for (auto& e : parsed.entries) {
                if (cat != litematica::CatalogCategory::All && e.category == litematica::CatalogCategory::Other) {
                    e.category = cat;
                }
                combined.push_back(std::move(e));
            }
            std::lock_guard<std::mutex> lock(mutex_);
            catalog_ui_.setEntries(std::move(combined));
            catalog_ui_.setStatusText("Loaded " + std::to_string(parsed.entries.size()) + " from mineschematic.com");
            updateHudLocked();
        }).detach();
    }

    void registerMenu() {
        (void)pl::modmenu::ModuleBuilder(kModuleId, "Citematica")
            .modId(kModId)
            .description("3D hologram blueprints, MineSchematic catalog, Minecraft/Glassmorphic UI & material list")
            .defaultEnabled(config_->value().enabled)
            .config("ui_theme_mode", "Catalog UI Theme", pl::modmenu::ConfigType::Radio,
                    config_->value().ui_theme_mode == 1 ? "Glassmorphic" : "Minecraft",
                    "Minecraft,Glassmorphic")
            .config("ui_glass_opacity", "Glass Opacity", pl::modmenu::ConfigType::SliderFloat,
                    std::to_string(config_->value().ui_glass_opacity), "0.25", "0.95")
            .config("layer_mode", "Layer Mode", pl::modmenu::ConfigType::Radio, "All", "All,Single,Below,Above")
            .config("active_layer_y", "Layer Y", pl::modmenu::ConfigType::SliderInt,
                    std::to_string(config_->value().active_layer_y), "-64", "320")
            .config("ghost_alpha", "Ghost Opacity", pl::modmenu::ConfigType::SliderFloat,
                    std::to_string(config_->value().ghost_alpha), "0.1", "0.9")
            .config("render_wireframe", "Wireframe Outlines", pl::modmenu::ConfigType::Toggle,
                    config_->value().render_wireframe ? "true" : "false")
            .config("render_distance", "Render Distance", pl::modmenu::ConfigType::SliderInt,
                    std::to_string(config_->value().render_distance), "16", "128")
            .onToggle([](std::string_view, bool en) { instance().onToggle(en); })
            .onConfigChanged([](std::string_view, std::string_view k, std::string_view v) {
                instance().onConfigChanged(k, v);
            })
            .registerModule();
    }

    void registerButtons() {
        (void)pl::modmenu::ButtonBuilder("citematica.catalog", "Build Catalog")
            .modId(kModId).moduleId(kModuleId).label("Catalog")
            .behavior(pl::modmenu::ButtonBehavior::Click)
            .stylePreset(pl::modmenu::ButtonStylePreset::Accent)
            .onEvent([](std::string_view, pl::modmenu::ButtonEvent ev, float) {
                if (ev == pl::modmenu::ButtonEvent::Click) instance().toggleCatalog();
            })
            .registerButton();

        (void)pl::modmenu::ButtonBuilder("citematica.load", "Load .litematic")
            .modId(kModId).moduleId(kModuleId).label("Schem")
            .behavior(pl::modmenu::ButtonBehavior::Click)
            .onEvent([](std::string_view, pl::modmenu::ButtonEvent ev, float) {
                if (ev == pl::modmenu::ButtonEvent::Click) instance().openSchematicPicker();
            })
            .registerButton();

        (void)pl::modmenu::ButtonBuilder("citematica.layer_up", "Layer +")
            .modId(kModId).moduleId(kModuleId).label("Y+")
            .behavior(pl::modmenu::ButtonBehavior::Click)
            .onEvent([](std::string_view, pl::modmenu::ButtonEvent ev, float) {
                if (ev == pl::modmenu::ButtonEvent::Click) instance().stepLayer(1);
            })
            .registerButton();

        (void)pl::modmenu::ButtonBuilder("citematica.layer_down", "Layer -")
            .modId(kModId).moduleId(kModuleId).label("Y-")
            .behavior(pl::modmenu::ButtonBehavior::Click)
            .onEvent([](std::string_view, pl::modmenu::ButtonEvent ev, float) {
                if (ev == pl::modmenu::ButtonEvent::Click) instance().stepLayer(-1);
            })
            .registerButton();
    }

    void registerCallbacks() {
        pl::render::RegisterRenderCallback([](const pl::render::RenderContext& ctx) {
            instance().onRender(ctx);
        });

        pl::input::registerKeyCallback([](const pl::input::KeyEvent& ev) -> bool {
            if (!ev.isKeyDown || !instance().enabled_) return false;
            if (ev.keyCode == 92) { instance().stepLayer(1); return true; }
            if (ev.keyCode == 93) { instance().stepLayer(-1); return true; }
            return false;
        });

        pl::input::registerTouchCallback([](const pl::input::TouchEvent& ev) -> bool {
            std::lock_guard<std::mutex> lock(instance().mutex_);
            if (!instance().enabled_ || !instance().catalog_ui_.isOpen()) return false;
            auto sz = pl::modmenu::getHudSurfaceSize();
            bool consumed = instance().catalog_ui_.handleTouch(ev.action, ev.x, ev.y, sz.width, sz.height);
            if (consumed) instance().updateHudLocked();
            return consumed;
        });
    }

    void onRender(const pl::render::RenderContext& ctx) {
        if (!enabled_) return;
        std::lock_guard<std::mutex> lock(mutex_);
        const auto& cfg = config_->value();
        renderer_.draw(ctx, placement_, cfg.ghost_alpha, cfg.render_wireframe, cfg.render_distance);
    }

    void updateHud() {
        std::lock_guard<std::mutex> lock(mutex_);
        updateHudLocked();
    }

    void updateHudLocked() {
        if (!enabled_) {
            pl::modmenu::submitDrawCommands(kModuleId, {});
            return;
        }
        std::vector<pl::modmenu::DrawCommand> cmds;
        if (catalog_ui_.isOpen()) {
            auto sz = pl::modmenu::getHudSurfaceSize();
            float w = sz.width > 0 ? sz.width : 1280.0f;
            float h = sz.height > 0 ? sz.height : 720.0f;
            cmds = catalog_ui_.buildDrawCommands(w, h);
        } else if (config_->value().show_hud_summary) {
            std::string title = placement_.hasSchematic()
                ? ("Citematica: " + placement_.schematic().name +
                   " | Y=" + std::to_string(placement_.active_layer_y) +
                   " | Blocks=" + std::to_string(placement_.schematic().totalNonAirBlocks()))
                : "Citematica: Tap Catalog or Schem to load a build";

            pl::modmenu::DrawCommand bg{};
            bg.type = pl::modmenu::DrawCommandType::RectFilled;
            bg.x = 16.0f; bg.y = 16.0f; bg.w = 360.0f; bg.h = 28.0f;
            bg.color = 0x9912161Eu;
            cmds.push_back(bg);

            pl::modmenu::DrawCommand txt{};
            txt.type = pl::modmenu::DrawCommandType::Text;
            txt.x = 24.0f; txt.y = 35.0f; txt.size = 14.0f;
            txt.color = 0xFF66EEFFu;
            txt.text = std::move(title);
            cmds.push_back(txt);
        }
        pl::modmenu::submitDrawCommands(kModuleId, cmds);
    }

    pl::log::Logger* logger_ = nullptr;
    std::unique_ptr<litematica::CatalogCache> cache_;
    std::unique_ptr<pl::config::ConfigFile<litematica::LitematicaConfig>> config_;
    litematica::SchematicPlacement placement_;
    litematica::render::GhostRenderer renderer_;
    citematica::ui::CatalogOverlay catalog_ui_;
    std::mutex mutex_;
    bool enabled_ = true;
};

} // namespace

PL_REGISTER_MOD(CitematicaMod, CitematicaMod::instance())
