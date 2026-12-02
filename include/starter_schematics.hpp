#pragma once

#include "litematic_loader.hpp"
#include "bedrock_blocks_1_26_60.hpp"
#include <string>

namespace litematica {

// Builds real in-memory Schematic objects for built-in starter builds
// so Citematica's catalog works 100% offline out of the box.
inline Schematic buildStarterHouseSchematic() {
    Schematic s;
    s.name = "Oak Starter House";
    s.author = "Citematica";
    s.description = "Cozy 7x5x7 survival oak & cobblestone starter cabin";
    s.version = 6;
    s.enclosing_size = {7, 5, 7};

    SchematicRegion reg;
    reg.name = "OakStarterHouse";
    reg.size = {7, 5, 7};
    reg.palette = {
        {"minecraft:air", "minecraft:air", {}, 0x000000u, true},
        {"minecraft:cobblestone", "minecraft:cobblestone", {}, bedrock::lookupBlockRgb("minecraft:cobblestone"), false},
        {"minecraft:oak_planks", "minecraft:oak_planks", {}, bedrock::lookupBlockRgb("minecraft:oak_planks"), false},
        {"minecraft:oak_log", "minecraft:oak_log", {}, bedrock::lookupBlockRgb("minecraft:oak_log"), false},
        {"minecraft:glass_pane", "minecraft:glass_pane", {}, bedrock::lookupBlockRgb("minecraft:glass_pane"), false},
        {"minecraft:oak_stairs", "minecraft:oak_stairs", {}, bedrock::lookupBlockRgb("minecraft:oak_stairs"), false},
    };
    reg.blocks.assign(7 * 5 * 7, 0);
    auto set = [&](int x, int y, int z, uint16_t idx) {
        reg.blocks[(static_cast<size_t>(y) * 7 + z) * 7 + x] = idx;
    };

    // Floor (y=0): cobblestone border + oak planks interior
    for (int x = 0; x < 7; ++x) {
        for (int z = 0; z < 7; ++z) {
            bool edge = (x == 0 || x == 6 || z == 0 || z == 6);
            set(x, 0, z, edge ? 1 : 2);
        }
    }
    // Walls (y=1..3): oak log corners, planks, glass windows, front door gap at (3,1..2,0)
    for (int y = 1; y <= 3; ++y) {
        for (int x = 0; x < 7; ++x) {
            for (int z = 0; z < 7; ++z) {
                bool edgeX = (x == 0 || x == 6);
                bool edgeZ = (z == 0 || z == 6);
                if (!edgeX && !edgeZ) continue;
                if (edgeX && edgeZ) { set(x, y, z, 3); continue; }
                if (z == 0 && x == 3 && (y == 1 || y == 2)) continue; // doorway
                if (y == 2 && (x == 2 || x == 4 || z == 3)) {
                    set(x, y, z, 4); // windows
                } else {
                    set(x, y, z, 2);
                }
            }
        }
    }
    // Pitched roof (y=4)
    for (int x = 0; x < 7; ++x) {
        for (int z = 0; z < 7; ++z) {
            if (x == 0 || x == 6 || z == 0 || z == 6) set(x, 4, z, 5);
            else set(x, 4, z, 2);
        }
    }

    s.regions.push_back(std::move(reg));
    return s;
}

inline Schematic buildWatchtowerSchematic() {
    Schematic s;
    s.name = "Stone Watchtower";
    s.author = "Citematica";
    s.description = "Compact 5x8x5 stone brick & oak lookout tower";
    s.version = 6;
    s.enclosing_size = {5, 8, 5};

    SchematicRegion reg;
    reg.name = "Watchtower";
    reg.size = {5, 8, 5};
    reg.palette = {
        {"minecraft:air", "minecraft:air", {}, 0x000000u, true},
        {"minecraft:stonebrick", "minecraft:stonebrick", {}, bedrock::lookupBlockRgb("minecraft:stonebrick"), false},
        {"minecraft:oak_planks", "minecraft:oak_planks", {}, bedrock::lookupBlockRgb("minecraft:oak_planks"), false},
        {"minecraft:oak_fence", "minecraft:oak_fence", {}, bedrock::lookupBlockRgb("minecraft:oak_fence"), false},
    };
    reg.blocks.assign(5 * 8 * 5, 0);
    auto set = [&](int x, int y, int z, uint16_t idx) {
        reg.blocks[(static_cast<size_t>(y) * 5 + z) * 5 + x] = idx;
    };

    for (int y = 0; y < 6; ++y) {
        for (int x = 0; x < 5; ++x) {
            for (int z = 0; z < 5; ++z) {
                bool edge = (x == 0 || x == 4 || z == 0 || z == 4);
                if (y == 0 || y == 5) {
                    set(x, y, z, edge ? 1 : 2);
                } else if (edge) {
                    if (z == 0 && x == 2 && (y == 1 || y == 2)) continue;
                    set(x, y, z, 1);
                }
            }
        }
    }
    // Battlements at y=6..7
    for (int x = 0; x < 5; ++x) {
        for (int z = 0; z < 5; ++z) {
            bool edge = (x == 0 || x == 4 || z == 0 || z == 4);
            if (!edge) continue;
            set(x, 6, z, 3);
            if ((x + z) % 2 == 0) set(x, 7, z, 1);
        }
    }

    s.regions.push_back(std::move(reg));
    return s;
}

} // namespace litematica
