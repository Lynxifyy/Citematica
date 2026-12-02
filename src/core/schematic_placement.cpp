#include "schematic_placement.hpp"
#include <algorithm>

namespace litematica {

bool SchematicPlacement::passesLayerFilter(int32_t worldY) const {
    switch (layer_mode) {
        case LayerMode::All: return true;
        case LayerMode::SingleLayer: return worldY == active_layer_y;
        case LayerMode::BelowLayer: return worldY <= active_layer_y;
        case LayerMode::AboveLayer: return worldY >= active_layer_y;
    }
    return true;
}

BlockPos SchematicPlacement::transformLocalToWorld(const SchematicRegion& region,
                                                     int32_t lx, int32_t ly, int32_t lz) const {
    const int32_t dx = region.dimX();
    const int32_t dz = region.dimZ();

    int32_t mx = lx;
    int32_t mz = lz;
    if (mirror == Mirror::AxisX) mx = (dx - 1) - lx;
    else if (mirror == Mirror::AxisZ) mz = (dz - 1) - lz;

    int32_t rx = mx;
    int32_t rz = mz;
    switch (rotation) {
        case Rotation::None:
            break;
        case Rotation::Clockwise90:
            rx = (dz - 1) - mz;
            rz = mx;
            break;
        case Rotation::Clockwise180:
            rx = (dx - 1) - mx;
            rz = (dz - 1) - mz;
            break;
        case Rotation::CounterClockwise90:
            rx = mz;
            rz = (dx - 1) - mx;
            break;
    }

    const int32_t regOffX = region.size.x < 0 ? region.position.x + region.size.x + 1 : region.position.x;
    const int32_t regOffY = region.size.y < 0 ? region.position.y + region.size.y + 1 : region.position.y;
    const int32_t regOffZ = region.size.z < 0 ? region.position.z + region.size.z + 1 : region.position.z;

    return {
        origin.x + regOffX + rx,
        origin.y + regOffY + ly,
        origin.z + regOffZ + rz,
    };
}

std::vector<PlacedBlock> SchematicPlacement::collectVisibleBlocks() const {
    std::vector<PlacedBlock> out;
    if (!visible) return out;

    for (const auto& region : schematic_.regions) {
        const int32_t dx = region.dimX();
        const int32_t dy = region.dimY();
        const int32_t dz = region.dimZ();

        for (int32_t ly = 0; ly < dy; ++ly) {
            for (int32_t lz = 0; lz < dz; ++lz) {
                for (int32_t lx = 0; lx < dx; ++lx) {
                    uint16_t idx = region.at(lx, ly, lz);
                    if (idx >= region.palette.size()) continue;
                    const auto& entry = region.palette[idx];
                    if (entry.is_air) continue;

                    BlockPos wp = transformLocalToWorld(region, lx, ly, lz);
                    if (!passesLayerFilter(wp.y)) continue;
                    out.push_back({wp, &entry});
                }
            }
        }
    }
    return out;
}

std::vector<MaterialCount> SchematicPlacement::computeMaterialList(const WorldBlockQueryFn& worldQuery) const {
    std::unordered_map<std::string, MaterialCount> counts;

    for (const auto& region : schematic_.regions) {
        const int32_t dx = region.dimX();
        const int32_t dy = region.dimY();
        const int32_t dz = region.dimZ();

        for (int32_t ly = 0; ly < dy; ++ly) {
            for (int32_t lz = 0; lz < dz; ++lz) {
                for (int32_t lx = 0; lx < dx; ++lx) {
                    uint16_t idx = region.at(lx, ly, lz);
                    if (idx >= region.palette.size()) continue;
                    const auto& entry = region.palette[idx];
                    if (entry.is_air) continue;

                    auto& mc = counts[entry.bedrock_name];
                    if (mc.bedrock_name.empty()) {
                        mc.bedrock_name = entry.bedrock_name;
                        mc.color_rgb = entry.color_rgb;
                    }
                    mc.total_required++;

                    if (worldQuery) {
                        BlockPos wp = transformLocalToWorld(region, lx, ly, lz);
                        if (worldQuery(wp) == entry.bedrock_name) {
                            mc.placed_correct++;
                        }
                    }
                }
            }
        }
    }

    std::vector<MaterialCount> list;
    list.reserve(counts.size());
    for (auto& [_, mc] : counts) list.push_back(std::move(mc));
    std::sort(list.begin(), list.end(), [](const MaterialCount& a, const MaterialCount& b) {
        return a.total_required > b.total_required;
    });
    return list;
}

std::vector<VerifyIssue> SchematicPlacement::verifyAgainstWorld(const WorldBlockQueryFn& worldQuery,
                                                                    size_t maxIssues) const {
    std::vector<VerifyIssue> issues;
    if (!worldQuery) return issues;

    for (const auto& region : schematic_.regions) {
        const int32_t dx = region.dimX();
        const int32_t dy = region.dimY();
        const int32_t dz = region.dimZ();

        for (int32_t ly = 0; ly < dy; ++ly) {
            for (int32_t lz = 0; lz < dz; ++lz) {
                for (int32_t lx = 0; lx < dx; ++lx) {
                    uint16_t idx = region.at(lx, ly, lz);
                    if (idx >= region.palette.size()) continue;
                    const auto& entry = region.palette[idx];
                    if (entry.is_air) continue;

                    BlockPos wp = transformLocalToWorld(region, lx, ly, lz);
                    if (!passesLayerFilter(wp.y)) continue;

                    std::string actual = worldQuery(wp);
                    if (actual == entry.bedrock_name) continue;

                    VerifyStatus st = (actual == "minecraft:air" || actual.empty())
                                          ? VerifyStatus::Missing
                                          : VerifyStatus::WrongBlock;
                    issues.push_back({wp, st, entry.bedrock_name, std::move(actual)});
                    if (issues.size() >= maxIssues) return issues;
                }
            }
        }
    }
    return issues;
}

} // namespace litematica
