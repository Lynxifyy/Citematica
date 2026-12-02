#include "litematic_loader.hpp"
#include "schematic_placement.hpp"
#include "bedrock_blocks_1_26_60.hpp"

#include <zlib.h>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <unordered_map>
#include <vector>

using namespace litematica;

namespace {

// Minimal big-endian NBT writer for generating a real gzip-compressed .litematic test fixture.
struct NbtWriter {
    std::vector<uint8_t> buf;

    void u8(uint8_t v) { buf.push_back(v); }
    void i16(int16_t v) {
        buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
        buf.push_back(static_cast<uint8_t>(v & 0xFF));
    }
    void i32(int32_t v) {
        buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
        buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
        buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
        buf.push_back(static_cast<uint8_t>(v & 0xFF));
    }
    void i64(int64_t v) {
        for (int s = 56; s >= 0; s -= 8) {
            buf.push_back(static_cast<uint8_t>((static_cast<uint64_t>(v) >> s) & 0xFF));
        }
    }
    void str(const std::string& s) {
        i16(static_cast<int16_t>(s.size()));
        buf.insert(buf.end(), s.begin(), s.end());
    }
    void tagHeader(uint8_t type, const std::string& name) {
        u8(type);
        str(name);
    }
};

std::vector<uint8_t> gzipCompress(const std::vector<uint8_t>& in) {
    z_stream zs{};
    deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 16 + MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
    zs.next_in = const_cast<Bytef*>(in.data());
    zs.avail_in = static_cast<uInt>(in.size());
    std::vector<uint8_t> out;
    uint8_t tmp[4096];
    int ret;
    do {
        zs.next_out = tmp;
        zs.avail_out = sizeof(tmp);
        ret = deflate(&zs, Z_FINISH);
        if (out.size() < zs.total_out) {
            out.insert(out.end(), tmp, tmp + (zs.total_out - out.size()));
        }
    } while (ret == Z_OK);
    deflateEnd(&zs);
    return out;
}

std::vector<uint8_t> buildSampleLitematic() {
    NbtWriter w;
    // Root Compound ""
    w.tagHeader(10, "");
    w.tagHeader(3, "Version"); w.i32(6);

    // Metadata
    w.tagHeader(10, "Metadata");
    w.tagHeader(8, "Name"); w.str("TinyWatchtower");
    w.tagHeader(8, "Author"); w.str("CaramelBuilder");
    w.u8(0); // End Metadata

    // Regions
    w.tagHeader(10, "Regions");
    w.tagHeader(10, "Tower");

    // Position (0,0,0)
    w.tagHeader(10, "Position");
    w.tagHeader(3, "x"); w.i32(0);
    w.tagHeader(3, "y"); w.i32(0);
    w.tagHeader(3, "z"); w.i32(0);
    w.u8(0);

    // Size (2, 2, 2) -> 8 blocks
    w.tagHeader(10, "Size");
    w.tagHeader(3, "x"); w.i32(2);
    w.tagHeader(3, "y"); w.i32(2);
    w.tagHeader(3, "z"); w.i32(2);
    w.u8(0);

    // BlockStatePalette: [0=air, 1=stone, 2=oak_planks, 3=short_grass(->tallgrass)]
    w.tagHeader(9, "BlockStatePalette");
    w.u8(10); // list of compounds
    w.i32(4);
    for (const char* name : {"minecraft:air", "minecraft:stone", "minecraft:oak_planks", "minecraft:short_grass"}) {
        w.tagHeader(8, "Name"); w.str(name);
        w.u8(0);
    }

    // BlockStates: 8 entries * 2 bits = 16 bits in 1 int64_t
    // Indices: (y=0: [1,1,1,1]), (y=1: [2,0,3,2])
    uint64_t packed = 0;
    uint8_t vals[8] = {1, 1, 1, 1, 2, 0, 3, 2};
    for (int i = 0; i < 8; ++i) {
        packed |= (static_cast<uint64_t>(vals[i]) << (i * 2));
    }
    w.tagHeader(12, "BlockStates");
    w.i32(1);
    w.i64(static_cast<int64_t>(packed));

    w.u8(0); // End Tower
    w.u8(0); // End Regions
    w.u8(0); // End Root

    return gzipCompress(w.buf);
}

} // namespace

int main() {
    auto gz = buildSampleLitematic();
    Schematic schem;
    std::string err;
    bool ok = SchematicLoader::loadFromMemory(gz.data(), gz.size(), "watchtower.litematic", schem, err);
    if (!ok) {
        std::cerr << "loadFromMemory failed: " << err << "\n";
        return 1;
    }

    assert(schem.name == "TinyWatchtower");
    assert(schem.author == "CaramelBuilder");
    assert(schem.regions.size() == 1);
    assert(schem.totalNonAirBlocks() == 7); // 4 stone + 2 oak_planks + 1 tallgrass

    SchematicPlacement placement;
    placement.setSchematic(schem);
    placement.origin = {100, 64, -20};

    // Mock world: 2 stone blocks already placed at (100,64,-20) and (101,64,-20),
    // plus wrong block (dirt) at (100,65,-20) where oak_planks is expected.
    std::unordered_map<BlockPos, std::string, BlockPosHash> world;
    world[{100, 64, -20}] = "minecraft:stone";
    world[{101, 64, -20}] = "minecraft:stone";
    world[{100, 65, -20}] = "minecraft:dirt";

    auto query = [&](const BlockPos& p) -> std::string {
        auto it = world.find(p);
        return it != world.end() ? it->second : "minecraft:air";
    };

    auto mats = placement.computeMaterialList(query);
    assert(mats.size() == 3);
    assert(mats[0].bedrock_name == "minecraft:stone");
    assert(mats[0].total_required == 4);
    assert(mats[0].placed_correct == 2);
    assert(mats[0].missing() == 2);

    auto issues = placement.verifyAgainstWorld(query);
    assert(issues.size() == 5); // 2 missing stone + 1 wrong oak_planks + 1 missing tallgrass + 1 missing oak_planks

    // Test SingleLayer filtering at Y=65
    placement.layer_mode = LayerMode::SingleLayer;
    placement.active_layer_y = 65;
    auto layerBlocks = placement.collectVisibleBlocks();
    assert(layerBlocks.size() == 3); // 2 oak_planks + 1 tallgrass

    // Test Bedrock 1.26.60 registry
    assert(bedrock::kVanillaBlocks.size() == 1466);
    assert(bedrock::isKnownBedrockBlock("minecraft:stone"));
    assert(bedrock::isKnownBedrockBlock("minecraft:oak_planks"));

    std::cout << "ALL LITEMATICA CORE TESTS PASSED (" << bedrock::kVanillaBlocks.size()
              << " Bedrock 1.26.60 blocks indexed)\n";
    return 0;
}
