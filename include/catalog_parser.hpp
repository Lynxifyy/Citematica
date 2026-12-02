#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace litematica {

enum class CatalogCategory : uint8_t {
    Houses = 0,
    Redstone,
    Farms,
    Medieval,
    Modern,
    Statues,
    Other
};

struct CatalogEntry {
    std::string id;
    std::string slug;
    std::string title;
    std::string author;
    CatalogCategory category = CatalogCategory::Other;
    std::string raw_category;
    std::vector<std::string> tags;
    std::string page_url;
    std::string download_url;
    std::string thumbnail_url;
    std::string description;
    std::string file_format; // "litematic", "schem", "schematic", or empty
    int64_t downloads = 0;
    int64_t likes = 0;
};

struct CatalogParseResult {
    bool ok = false;
    bool is_json = false;
    std::vector<CatalogEntry> entries;
    int64_t total_count = 0;
    int32_t page = 1;
    bool has_more = false;
    std::string error;
};

class CatalogParser {
public:
    static constexpr std::string_view kDefaultBaseUrl = "https://mineschematic.com";

    // Auto-detects JSON vs HTML response and parses into CatalogParseResult.
    static CatalogParseResult parseResponse(std::string_view response_body,
                                            std::string_view base_url = kDefaultBaseUrl);

    // Parses JSON array or object responses (including common wrapper keys and __NEXT_DATA__ payloads).
    static CatalogParseResult parseJson(std::string_view json_text,
                                        std::string_view base_url = kDefaultBaseUrl);

    // Parses HTML catalog pages (e.g. https://mineschematic.com/browse) via embedded JSON or
    // anchor/card extraction fallback for /schematic/..., .litematic, and .schem URLs.
    static CatalogParseResult parseHtml(std::string_view html_text,
                                        std::string_view base_url = kDefaultBaseUrl);

    // Serializes a CatalogParseResult to compact JSON (used by CatalogCache and debugging).
    static std::string serializeToJson(const CatalogParseResult& result);

    // Normalizes a raw category string into one of the 7 canonical CatalogCategory values.
    static CatalogCategory normalizeCategory(std::string_view raw_category) noexcept;

    // Normalizes category using raw_category first, then tags, then fallback text (e.g. title).
    static CatalogCategory normalizeCategory(std::string_view raw_category,
                                             const std::vector<std::string>& tags,
                                             std::string_view fallback_text = {}) noexcept;

    static std::string_view categoryToString(CatalogCategory category) noexcept;

    // Resolves a relative or protocol-relative URL against base_url.
    static std::string resolveUrl(std::string_view url,
                                  std::string_view base_url = kDefaultBaseUrl);

    // Decodes common HTML character entities (&amp;, &quot;, &#39;, numeric &#...; / &#x...;).
    static std::string decodeHtmlEntities(std::string_view input);

    // Infers file format ("litematic", "schem", "schematic") from a URL or filename.
    static std::string inferFileFormat(std::string_view url_or_name);
};

class CatalogCache {
public:
    explicit CatalogCache(std::filesystem::path cache_dir);

    const std::filesystem::path& cacheDir() const noexcept { return cache_dir_; }

    // Builds a deterministic, filesystem-safe cache key filename stem for a URL or query key.
    static std::string makeKeyHash(std::string_view key);

    // Raw HTTP response caching (JSON or HTML).
    bool saveRawResponse(std::string_view key, std::string_view payload) const;
    bool loadRawResponse(std::string_view key,
                         std::string& out_payload,
                         std::chrono::seconds max_age = std::chrono::hours(6)) const;

    // Parsed catalog result caching (stored as normalized JSON).
    bool saveCatalog(std::string_view key, const CatalogParseResult& result) const;
    bool loadCatalog(std::string_view key,
                     CatalogParseResult& out_result,
                     std::chrono::seconds max_age = std::chrono::hours(6)) const;

    bool isFresh(std::string_view key,
                 bool parsed_catalog,
                 std::chrono::seconds max_age) const;

    bool invalidate(std::string_view key) const;
    size_t pruneExpired(std::chrono::seconds max_age) const;
    size_t clear() const;

private:
    std::filesystem::path cache_dir_;

    std::filesystem::path rawPathFor(std::string_view key) const;
    std::filesystem::path parsedPathFor(std::string_view key) const;

    static bool writeFileAtomic(const std::filesystem::path& target, std::string_view content);
    static bool readFileIfFresh(const std::filesystem::path& target,
                                std::chrono::seconds max_age,
                                std::string& out_content);
    static bool isFileFresh(const std::filesystem::path& target, std::chrono::seconds max_age);
};

} // namespace litematica
