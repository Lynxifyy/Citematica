#pragma once

#include "litematic_loader.hpp"
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace litematica {

enum class LayerMode : int {
    All = 0,
    SingleLayer = 1,
    BelowLayer = 2,
    AboveLayer = 3,
};

enum class Rotation : int {
    None = 0,
    Clockwise90 = 1,
    Clockwise180 = 2,
    CounterClockwise90 = 3,
};

enum class Mirror : int {
    None = 0,
    AxisX = 1,
    AxisZ = 2,
};

enum class VerifyStatus : uint8_t {
    Correct = 0,
    Missing = 1,
    WrongBlock = 2,
};

struct PlacedBlock {
    BlockPos world_pos;
    const PaletteEntry* entry = nullptr;
};

struct MaterialCount {
    std::string bedrock_name;
    uint32_t color_rgb = 0x66CCFFu;
    uint32_t total_required = 0;
    uint32_t placed_correct = 0;
    uint32_t missing() const {
        return total_required > placed_correct ? (total_required - placed_correct) : 0;
    }
};

struct VerifyIssue {
    BlockPos world_pos;
    VerifyStatus status;
    std::string expected_block;
    std::string actual_block;
};

// Callback returning the Bedrock block identifier at worldPos (e.g. "minecraft:air", "minecraft:stone").
using WorldBlockQueryFn = std::function<std::string(const BlockPos&)>;

class SchematicPlacement {
public:
    BlockPos origin{0, 64, 0};
    Rotation rotation = Rotation::None;
    Mirror mirror = Mirror::None;
    LayerMode layer_mode = LayerMode::All;
    int32_t active_layer_y = 64;
    bool visible = true;

    void setSchematic(Schematic schem) { schematic_ = std::move(schem); }
    const Schematic& schematic() const { return schematic_; }
    bool hasSchematic() const { return !schematic_.regions.empty(); }

    void nudge(int32_t dx, int32_t dy, int32_t dz) {
        origin.x += dx;
        origin.y += dy;
        origin.z += dz;
    }

    bool passesLayerFilter(int32_t worldY) const;
    BlockPos transformLocalToWorld(const SchematicRegion& region, int32_t lx, int32_t ly, int32_t lz) const;

    // Collects all visible non-air blocks for rendering (optionally filtered by layer).
    std::vector<PlacedBlock> collectVisibleBlocks() const;

    // Computes sorted material list; if worldQuery is provided, also counts placed_correct.
    std::vector<MaterialCount> computeMaterialList(const WorldBlockQueryFn& worldQuery = nullptr) const;

    // Runs schematic verifier against the world.
    std::vector<VerifyIssue> verifyAgainstWorld(const WorldBlockQueryFn& worldQuery, size_t maxIssues = 2048) const;

private:
    Schematic schematic_;
};

} // namespace litematica
