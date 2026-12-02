#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace litematica {

enum class CatalogCategory : uint8_t {
    All = 0,
    Houses,
    Redstone,
    Farms,
    Medieval,
    Modern,
    Statues,
    Other,
};

inline constexpr std::array<CatalogCategory, 8> allCatalogCategories() noexcept {
    return {
        CatalogCategory::All,
        CatalogCategory::Houses,
        CatalogCategory::Redstone,
        CatalogCategory::Farms,
        CatalogCategory::Medieval,
        CatalogCategory::Modern,
        CatalogCategory::Statues,
        CatalogCategory::Other,
    };
}

inline constexpr std::string_view categoryToString(CatalogCategory category) noexcept {
    switch (category) {
        case CatalogCategory::All:      return "All";
        case CatalogCategory::Houses:   return "Houses";
        case CatalogCategory::Redstone: return "Redstone";
        case CatalogCategory::Farms:    return "Farms";
        case CatalogCategory::Medieval: return "Medieval";
        case CatalogCategory::Modern:   return "Modern";
        case CatalogCategory::Statues:  return "Statues";
        case CatalogCategory::Other:    return "Other";
    }
    return "Other";
}

namespace detail {

inline std::string toLowerAscii(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (unsigned char ch : input) {
        out.push_back(static_cast<char>(std::tolower(ch)));
    }
    return out;
}

inline bool containsCaseInsensitive(std::string_view haystack, std::string_view needle) {
    if (needle.empty()) {
        return true;
    }
    const std::string h = toLowerAscii(haystack);
    const std::string n = toLowerAscii(needle);
    return h.find(n) != std::string::npos;
}

inline bool startsWithCaseInsensitive(std::string_view haystack, std::string_view needle) {
    if (needle.empty()) {
        return true;
    }
    if (haystack.size() < needle.size()) {
        return false;
    }
    return toLowerAscii(haystack.substr(0, needle.size())) == toLowerAscii(needle);
}

} // namespace detail

inline CatalogCategory categoryFromString(std::string_view text) {
    const std::string lower = detail::toLowerAscii(text);
    if (lower == "all" || lower.empty()) {
        return CatalogCategory::All;
    }
    if (lower == "houses" || lower == "house") {
        return CatalogCategory::Houses;
    }
    if (lower == "redstone") {
        return CatalogCategory::Redstone;
    }
    if (lower == "farms" || lower == "farm") {
        return CatalogCategory::Farms;
    }
    if (lower == "medieval") {
        return CatalogCategory::Medieval;
    }
    if (lower == "modern") {
        return CatalogCategory::Modern;
    }
    if (lower == "statues" || lower == "statue") {
        return CatalogCategory::Statues;
    }
    return CatalogCategory::Other;
}

struct CatalogDimensions {
    int32_t width = 0;  // X axis
    int32_t height = 0; // Y axis
    int32_t length = 0; // Z axis

    constexpr bool isValid() const noexcept {
        return width > 0 && height > 0 && length > 0;
    }

    constexpr int64_t volume() const noexcept {
        return static_cast<int64_t>(width) * static_cast<int64_t>(height) * static_cast<int64_t>(length);
    }

    std::string toString() const {
        return std::to_string(width) + "x" + std::to_string(height) + "x" + std::to_string(length);
    }

    constexpr bool operator==(const CatalogDimensions& other) const noexcept {
        return width == other.width && height == other.height && length == other.length;
    }
};

struct CatalogEntry {
    std::string id;
    std::string title;
    std::string author;
    CatalogCategory category = CatalogCategory::Other;
    CatalogDimensions dimensions{};
    uint32_t block_count = 0;
    uint64_t downloads = 0;
    std::string thumbnail_url;
    std::string download_url;
    std::string page_url;
    std::string description;
    uint64_t created_timestamp = 0;
    bool is_builtin = false;
    std::string slug;
    std::string raw_category;
    std::vector<std::string> tags;
    std::string file_format; // "litematic", "schem", "schematic", or empty
    uint64_t likes = 0;
};

enum class CatalogSortOrder : uint8_t {
    Newest = 0,
    Popular,
    Category,
    SearchQuery,
};

inline constexpr std::array<CatalogSortOrder, 4> allCatalogSortOrders() noexcept {
    return {
        CatalogSortOrder::Newest,
        CatalogSortOrder::Popular,
        CatalogSortOrder::Category,
        CatalogSortOrder::SearchQuery,
    };
}

inline constexpr std::string_view sortOrderToString(CatalogSortOrder sort) noexcept {
    switch (sort) {
        case CatalogSortOrder::Newest:      return "Newest";
        case CatalogSortOrder::Popular:     return "Popular";
        case CatalogSortOrder::Category:    return "Category";
        case CatalogSortOrder::SearchQuery: return "SearchQuery";
    }
    return "Popular";
}

struct CatalogFilter {
    CatalogCategory category = CatalogCategory::All;
    std::string search_query;
    CatalogSortOrder sort_by = CatalogSortOrder::Popular;
    bool offline_only = false;

    bool matches(const CatalogEntry& entry) const {
        if (offline_only && !entry.is_builtin) {
            return false;
        }
        if (category != CatalogCategory::All && entry.category != category) {
            return false;
        }
        if (!search_query.empty()) {
            const bool hit =
                detail::containsCaseInsensitive(entry.title, search_query) ||
                detail::containsCaseInsensitive(entry.author, search_query) ||
                detail::containsCaseInsensitive(entry.description, search_query) ||
                detail::containsCaseInsensitive(categoryToString(entry.category), search_query);
            if (!hit) {
                return false;
            }
        }
        return true;
    }

    bool isDefault() const noexcept {
        return category == CatalogCategory::All &&
               search_query.empty() &&
               sort_by == CatalogSortOrder::Popular &&
               !offline_only;
    }
};

inline std::vector<CatalogEntry> builtInStarterCatalog() {
    return {
        CatalogEntry{
            .id = "builtin-oak-starter-house",
            .title = "Oak Starter House",
            .author = "Citematica",
            .category = CatalogCategory::Houses,
            .dimensions = {11, 8, 11},
            .block_count = 342,
            .downloads = 12850,
            .thumbnail_url = "",
            .download_url = "builtin://oak_starter_house.litematic",
            .page_url = "",
            .description = "Cozy beginner survival house built from oak logs, planks, cobblestone trim, and a compact porch.",
            .created_timestamp = 1733000100ULL,
            .is_builtin = true,
            .slug = "",
            .raw_category = "",
            .tags = {},
            .file_format = "",
            .likes = 0,
        },
        CatalogEntry{
            .id = "builtin-watchtower",
            .title = "Watchtower",
            .author = "Citematica",
            .category = CatalogCategory::Medieval,
            .dimensions = {9, 19, 9},
            .block_count = 684,
            .downloads = 9420,
            .thumbnail_url = "",
            .download_url = "builtin://watchtower.litematic",
            .page_url = "",
            .description = "Tall stone-brick and spruce lookout watchtower with battlements, spiral ladder shaft, and beacon-ready roof.",
            .created_timestamp = 1733000200ULL,
            .is_builtin = true,
            .slug = "",
            .raw_category = "",
            .tags = {},
            .file_format = "",
            .likes = 0,
        },
        CatalogEntry{
            .id = "builtin-auto-smelter",
            .title = "Compact 4-Furnace Auto-Smelter",
            .author = "Citematica",
            .category = CatalogCategory::Redstone,
            .dimensions = {7, 5, 5},
            .block_count = 118,
            .downloads = 7610,
            .thumbnail_url = "",
            .download_url = "builtin://auto_smelter.litematic",
            .page_url = "",
            .description = "Hopper-fed starter smelting array with dual input/fuel chests and an automatic output collector.",
            .created_timestamp = 1733000300ULL,
            .is_builtin = true,
            .slug = "",
            .raw_category = "",
            .tags = {},
            .file_format = "",
            .likes = 0,
        },
        CatalogEntry{
            .id = "builtin-crop-farm",
            .title = "Starter 9x9 Irrigated Crop Farm",
            .author = "Citematica",
            .category = CatalogCategory::Farms,
            .dimensions = {11, 4, 11},
            .block_count = 196,
            .downloads = 6890,
            .thumbnail_url = "",
            .download_url = "builtin://starter_crop_farm.litematic",
            .page_url = "",
            .description = "Fenced 9x9 farmland plot around a single water source with lantern posts and composter storage.",
            .created_timestamp = 1733000400ULL,
            .is_builtin = true,
            .slug = "",
            .raw_category = "",
            .tags = {},
            .file_format = "",
            .likes = 0,
        },
        CatalogEntry{
            .id = "builtin-modern-micro-villa",
            .title = "Modern Micro Villa",
            .author = "Citematica",
            .category = CatalogCategory::Modern,
            .dimensions = {13, 7, 11},
            .block_count = 510,
            .downloads = 5430,
            .thumbnail_url = "",
            .download_url = "builtin://modern_micro_villa.litematic",
            .page_url = "",
            .description = "Clean white-concrete and tinted-glass two-story modern home with a cantilevered terrace.",
            .created_timestamp = 1733000500ULL,
            .is_builtin = true,
            .slug = "",
            .raw_category = "",
            .tags = {},
            .file_format = "",
            .likes = 0,
        },
        CatalogEntry{
            .id = "builtin-creeper-statue",
            .title = "Stone Creeper Statue",
            .author = "Citematica",
            .category = CatalogCategory::Statues,
            .dimensions = {8, 16, 8},
            .block_count = 412,
            .downloads = 4310,
            .thumbnail_url = "",
            .download_url = "builtin://stone_creeper_statue.litematic",
            .page_url = "",
            .description = "Classic 2:1 pixel-scale stone and mossy-cobblestone creeper monument for base entrances.",
            .created_timestamp = 1733000600ULL,
            .is_builtin = true,
            .slug = "",
            .raw_category = "",
            .tags = {},
            .file_format = "",
            .likes = 0,
        },
        CatalogEntry{
            .id = "builtin-nether-portal-shrine",
            .title = "Nether Portal Shrine",
            .author = "Citematica",
            .category = CatalogCategory::Other,
            .dimensions = {9, 8, 7},
            .block_count = 228,
            .downloads = 5120,
            .thumbnail_url = "",
            .download_url = "builtin://nether_portal_shrine.litematic",
            .page_url = "",
            .description = "Ruined blackstone arch framing a standard Nether portal with soul-lantern accents.",
            .created_timestamp = 1733000700ULL,
            .is_builtin = true,
            .slug = "",
            .raw_category = "",
            .tags = {},
            .file_format = "",
            .likes = 0,
        },
    };
}

class CatalogManager {
public:
    CatalogManager() {
        resetToFallback();
    }

    void resetToFallback() {
        entries_ = builtInStarterCatalog();
        using_fallback_ = true;
    }

    void setEntries(std::vector<CatalogEntry> entries) {
        if (entries.empty()) {
            resetToFallback();
            return;
        }
        entries_ = std::move(entries);
        using_fallback_ = false;
    }

    void appendEntry(CatalogEntry entry) {
        entries_.push_back(std::move(entry));
    }

    bool isUsingFallback() const noexcept {
        return using_fallback_;
    }

    size_t totalCount() const noexcept {
        return entries_.size();
    }

    const std::vector<CatalogEntry>& allEntries() const noexcept {
        return entries_;
    }

    void setCategory(CatalogCategory category) noexcept {
        filter_.category = category;
    }

    CatalogCategory activeCategory() const noexcept {
        return filter_.category;
    }

    void setSearchQuery(std::string query) {
        filter_.search_query = std::move(query);
    }

    const std::string& searchQuery() const noexcept {
        return filter_.search_query;
    }

    void setSortOrder(CatalogSortOrder sort) noexcept {
        filter_.sort_by = sort;
    }

    CatalogSortOrder sortOrder() const noexcept {
        return filter_.sort_by;
    }

    void setOfflineOnly(bool offlineOnly) noexcept {
        filter_.offline_only = offlineOnly;
    }

    bool offlineOnly() const noexcept {
        return filter_.offline_only;
    }

    void setFilter(CatalogFilter filter) {
        filter_ = std::move(filter);
    }

    const CatalogFilter& filter() const noexcept {
        return filter_;
    }

    const CatalogEntry* findById(std::string_view id) const noexcept {
        for (const auto& entry : entries_) {
            if (entry.id == id) {
                return &entry;
            }
        }
        return nullptr;
    }

    size_t countForCategory(CatalogCategory category) const noexcept {
        if (category == CatalogCategory::All) {
            return entries_.size();
        }
        size_t count = 0;
        for (const auto& entry : entries_) {
            if (entry.category == category) {
                ++count;
            }
        }
        return count;
    }

    std::vector<const CatalogEntry*> filteredEntries() const {
        return query(filter_);
    }

    std::vector<const CatalogEntry*> query(const CatalogFilter& f) const {
        std::vector<const CatalogEntry*> result;
        result.reserve(entries_.size());
        for (const auto& entry : entries_) {
            if (f.matches(entry)) {
                result.push_back(&entry);
            }
        }

        const auto scoreEntry = [&f](const CatalogEntry& e) -> int {
            if (f.search_query.empty()) {
                return 0;
            }
            const std::string q = detail::toLowerAscii(f.search_query);
            const std::string title = detail::toLowerAscii(e.title);
            if (title == q) {
                return 5;
            }
            if (detail::startsWithCaseInsensitive(e.title, f.search_query)) {
                return 4;
            }
            if (title.find(q) != std::string::npos) {
                return 3;
            }
            if (detail::containsCaseInsensitive(e.author, f.search_query) ||
                detail::containsCaseInsensitive(categoryToString(e.category), f.search_query)) {
                return 2;
            }
            if (detail::containsCaseInsensitive(e.description, f.search_query)) {
                return 1;
            }
            return 0;
        };

        std::sort(result.begin(), result.end(), [&](const CatalogEntry* a, const CatalogEntry* b) {
            switch (f.sort_by) {
                case CatalogSortOrder::Newest:
                    if (a->created_timestamp != b->created_timestamp) {
                        return a->created_timestamp > b->created_timestamp;
                    }
                    if (a->downloads != b->downloads) {
                        return a->downloads > b->downloads;
                    }
                    return a->title < b->title;

                case CatalogSortOrder::Popular:
                    if (a->downloads != b->downloads) {
                        return a->downloads > b->downloads;
                    }
                    if (a->created_timestamp != b->created_timestamp) {
                        return a->created_timestamp > b->created_timestamp;
                    }
                    return a->title < b->title;

                case CatalogSortOrder::Category:
                    if (a->category != b->category) {
                        return static_cast<uint8_t>(a->category) < static_cast<uint8_t>(b->category);
                    }
                    if (a->downloads != b->downloads) {
                        return a->downloads > b->downloads;
                    }
                    return a->title < b->title;

                case CatalogSortOrder::SearchQuery: {
                    const int sa = scoreEntry(*a);
                    const int sb = scoreEntry(*b);
                    if (sa != sb) {
                        return sa > sb;
                    }
                    if (a->downloads != b->downloads) {
                        return a->downloads > b->downloads;
                    }
                    return a->title < b->title;
                }
            }
            return a->title < b->title;
        });

        return result;
    }

private:
    std::vector<CatalogEntry> entries_;
    CatalogFilter filter_{};
    bool using_fallback_ = true;
};

using CategoryManager = CatalogManager;

} // namespace litematica
