#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace litematica {

struct BlockPos {
    int32_t x = 0;
    int32_t y = 0;
    int32_t z = 0;

    bool operator==(const BlockPos& o) const {
        return x == o.x && y == o.y && z == o.z;
    }
};

struct BlockPosHash {
    size_t operator()(const BlockPos& p) const noexcept {
        uint64_t h = static_cast<uint64_t>(static_cast<uint32_t>(p.x)) * 73856093ULL;
        h ^= static_cast<uint64_t>(static_cast<uint32_t>(p.y)) * 19349663ULL;
        h ^= static_cast<uint64_t>(static_cast<uint32_t>(p.z)) * 83492791ULL;
        return static_cast<size_t>(h);
    }
};

struct PaletteEntry {
    std::string java_name;
    std::string bedrock_name;
    std::unordered_map<std::string, std::string> properties;
    uint32_t color_rgb = 0x66CCFFu;
    bool is_air = false;
};

struct SchematicRegion {
    std::string name;
    BlockPos position{}; // offset relative to schematic origin
    BlockPos size{};     // signed size in .litematic; normalized internally
    std::vector<PaletteEntry> palette;
    // Flat array of palette indices of size (abs(size.x) * abs(size.y) * abs(size.z))
    // Indexed as (y * dimZ + z) * dimX + x
    std::vector<uint16_t> blocks;

    int32_t dimX() const { return size.x < 0 ? -size.x : size.x; }
    int32_t dimY() const { return size.y < 0 ? -size.y : size.y; }
    int32_t dimZ() const { return size.z < 0 ? -size.z : size.z; }

    uint16_t at(int32_t lx, int32_t ly, int32_t lz) const {
        return blocks[(static_cast<size_t>(ly) * dimZ() + lz) * dimX() + lx];
    }
};

struct Schematic {
    std::string name;
    std::string author;
    std::string description;
    int32_t version = 0;
    BlockPos enclosing_size{};
    std::vector<SchematicRegion> regions;

    size_t totalNonAirBlocks() const;
};

class SchematicLoader {
public:
    static bool loadFromFile(const std::string& path, Schematic& out, std::string& error);
    static bool loadFromMemory(const uint8_t* data, size_t size, const std::string& filenameHint,
                               Schematic& out, std::string& error);

    static std::string mapJavaToBedrockBlock(const std::string& javaName);
};

} // namespace litematica
