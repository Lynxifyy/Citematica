#include "litematic_loader.hpp"
#include "bedrock_blocks_1_26_60.hpp"
#include "nbt.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <unordered_map>

namespace litematica {

namespace {

int ceilLog2(size_t n) {
    int bits = 0;
    size_t v = 1;
    while (v < n) {
        v <<= 1;
        ++bits;
    }
    return bits;
}

uint32_t readPackedBits(const std::vector<int64_t>& longs, size_t index, int bitsPerEntry) {
    const uint64_t mask = (1ULL << bitsPerEntry) - 1ULL;
    const size_t bitOffset = index * static_cast<size_t>(bitsPerEntry);
    const size_t startLong = bitOffset / 64;
    const size_t startBit = bitOffset % 64;

    if (startLong >= longs.size()) return 0;
    uint64_t word = static_cast<uint64_t>(longs[startLong]);
    uint64_t val = (word >> startBit) & mask;

    if (startBit + bitsPerEntry > 64 && (startLong + 1) < longs.size()) {
        const size_t endBits = 64 - startBit;
        uint64_t nextWord = static_cast<uint64_t>(longs[startLong + 1]);
        val |= (nextWord << endBits) & mask;
    }
    return static_cast<uint32_t>(val);
}

BlockPos readBlockPos(const nbt::TagPtr& compound) {
    BlockPos p{};
    if (!compound) return p;
    if (auto x = compound->get("x")) p.x = x->asInt();
    if (auto y = compound->get("y")) p.y = y->asInt();
    if (auto z = compound->get("z")) p.z = z->asInt();
    return p;
}

bool isAirName(const std::string& name) {
    return name == "minecraft:air" || name == "minecraft:cave_air" || name == "minecraft:void_air";
}

bool parseLitematic(const nbt::TagPtr& root, Schematic& out, std::string& error) {
    if (auto ver = root->get("Version")) out.version = ver->asInt();
    if (auto meta = root->get("Metadata")) {
        if (auto n = meta->get("Name")) out.name = n->asString();
        if (auto a = meta->get("Author")) out.author = a->asString();
        if (auto d = meta->get("Description")) out.description = d->asString();
        if (auto es = meta->get("EnclosingSize")) out.enclosing_size = readBlockPos(es);
    }

    auto regionsTag = root->get("Regions");
    if (!regionsTag || !regionsTag->isCompound()) {
        error = "Missing Regions compound in .litematic";
        return false;
    }

    for (const auto& [regName, regTag] : *regionsTag->asCompound()) {
        if (!regTag || !regTag->isCompound()) continue;

        SchematicRegion region;
        region.name = regName;
        region.position = readBlockPos(regTag->get("Position"));
        region.size = readBlockPos(regTag->get("Size"));

        const int32_t dx = region.dimX();
        const int32_t dy = region.dimY();
        const int32_t dz = region.dimZ();
        if (dx <= 0 || dy <= 0 || dz <= 0) continue;

        auto palTag = regTag->get("BlockStatePalette");
        if (!palTag || !palTag->isList()) {
            error = "Missing BlockStatePalette in region " + regName;
            return false;
        }
        const auto* palList = palTag->asList();
        region.palette.reserve(palList->items.size());
        for (const auto& item : palList->items) {
            PaletteEntry pe;
            if (auto n = item->get("Name")) pe.java_name = n->asString("minecraft:air");
            pe.bedrock_name = SchematicLoader::mapJavaToBedrockBlock(pe.java_name);
            pe.is_air = isAirName(pe.bedrock_name);
            pe.color_rgb = bedrock::lookupBlockRgb(pe.bedrock_name);
            if (auto props = item->get("Properties")) {
                if (auto* pm = props->asCompound()) {
                    for (const auto& [k, v] : *pm) {
                        pe.properties.emplace(k, v->asString());
                    }
                }
            }
            region.palette.push_back(std::move(pe));
        }

        const size_t volume = static_cast<size_t>(dx) * dy * dz;
        region.blocks.assign(volume, 0);

        auto statesTag = regTag->get("BlockStates");
        if (statesTag && statesTag->asLongArray()) {
            const auto& longs = *statesTag->asLongArray();
            int bitsPerEntry = std::max(2, ceilLog2(region.palette.size()));
            for (size_t i = 0; i < volume; ++i) {
                uint32_t idx = readPackedBits(longs, i, bitsPerEntry);
                if (idx < region.palette.size()) {
                    region.blocks[i] = static_cast<uint16_t>(idx);
                }
            }
        }
        out.regions.push_back(std::move(region));
    }

    if (out.regions.empty()) {
        error = "No valid regions found in .litematic";
        return false;
    }
    return true;
}

bool parseSpongeSchem(const nbt::TagPtr& root, Schematic& out, std::string& error) {
    auto wTag = root->get("Width");
    auto hTag = root->get("Height");
    auto lTag = root->get("Length");
    if (!wTag || !hTag || !lTag) {
        error = "Not a valid Sponge .schem (missing Width/Height/Length)";
        return false;
    }
    int32_t dx = wTag->asInt();
    int32_t dy = hTag->asInt();
    int32_t dz = lTag->asInt();
    if (dx <= 0 || dy <= 0 || dz <= 0) {
        error = "Invalid .schem dimensions";
        return false;
    }

    SchematicRegion region;
    region.name = "main";
    region.size = {dx, dy, dz};
    out.enclosing_size = {dx, dy, dz};

    auto palTag = root->get("Palette");
    auto dataTag = root->get("BlockData");
    if (!palTag || !palTag->isCompound() || !dataTag || !dataTag->asByteArray()) {
        error = "Missing Palette or BlockData in .schem";
        return false;
    }

    int32_t maxId = 0;
    for (const auto& [_, v] : *palTag->asCompound()) {
        maxId = std::max(maxId, v->asInt());
    }
    region.palette.resize(static_cast<size_t>(maxId) + 1);
    for (const auto& [rawState, v] : *palTag->asCompound()) {
        int32_t id = v->asInt();
        if (id < 0) continue;
        std::string blockName = rawState;
        auto bracket = rawState.find('[');
        if (bracket != std::string::npos) blockName = rawState.substr(0, bracket);

        PaletteEntry pe;
        pe.java_name = blockName;
        pe.bedrock_name = SchematicLoader::mapJavaToBedrockBlock(blockName);
        pe.is_air = isAirName(pe.bedrock_name);
        pe.color_rgb = bedrock::lookupBlockRgb(pe.bedrock_name);
        region.palette[static_cast<size_t>(id)] = std::move(pe);
    }

    const size_t volume = static_cast<size_t>(dx) * dy * dz;
    region.blocks.assign(volume, 0);
    const auto& bytes = *dataTag->asByteArray();
    size_t bi = 0;
    for (size_t i = 0; i < volume && bi < bytes.size(); ++i) {
        uint32_t val = 0;
        int shift = 0;
        while (bi < bytes.size()) {
            uint8_t b = static_cast<uint8_t>(bytes[bi++]);
            val |= static_cast<uint32_t>(b & 0x7F) << shift;
            if ((b & 0x80) == 0) break;
            shift += 7;
        }
        if (val < region.palette.size()) {
            region.blocks[i] = static_cast<uint16_t>(val);
        }
    }
    out.regions.push_back(std::move(region));
    return true;
}

} // namespace

size_t Schematic::totalNonAirBlocks() const {
    size_t count = 0;
    for (const auto& r : regions) {
        for (uint16_t idx : r.blocks) {
            if (idx < r.palette.size() && !r.palette[idx].is_air) ++count;
        }
    }
    return count;
}

std::string SchematicLoader::mapJavaToBedrockBlock(const std::string& javaName) {
    static const std::unordered_map<std::string, std::string> kJavaToBedrock = {
        {"minecraft:short_grass", "minecraft:tallgrass"},
        {"minecraft:grass", "minecraft:tallgrass"},
        {"minecraft:bricks", "minecraft:brick_block"},
        {"minecraft:stone_bricks", "minecraft:stonebrick"},
        {"minecraft:mossy_stone_bricks", "minecraft:stonebrick"},
        {"minecraft:cracked_stone_bricks", "minecraft:stonebrick"},
        {"minecraft:chiseled_stone_bricks", "minecraft:stonebrick"},
        {"minecraft:nether_bricks", "minecraft:nether_brick"},
        {"minecraft:red_nether_bricks", "minecraft:red_nether_brick"},
        {"minecraft:quartz_bricks", "minecraft:quartz_bricks"},
        {"minecraft:oak_wall_sign", "minecraft:wall_sign"},
        {"minecraft:spruce_wall_sign", "minecraft:spruce_wall_sign"},
        {"minecraft:terracotta", "minecraft:hardened_clay"},
        {"minecraft:note_block", "minecraft:noteblock"},
        {"minecraft:cobweb", "minecraft:web"},
        {"minecraft:lily_pad", "minecraft:waterlily"},
        {"minecraft:snow_block", "minecraft:snow"},
        {"minecraft:snow", "minecraft:snow_layer"},
        {"minecraft:magma_block", "minecraft:magma"},
        {"minecraft:end_stone_bricks", "minecraft:end_bricks"},
        {"minecraft:sugar_cane", "minecraft:reeds"},
        {"minecraft:cave_air", "minecraft:air"},
        {"minecraft:void_air", "minecraft:air"},
    };

    auto it = kJavaToBedrock.find(javaName);
    if (it != kJavaToBedrock.end()) return it->second;
    if (bedrock::isKnownBedrockBlock(javaName)) return javaName;
    return javaName;
}

bool SchematicLoader::loadFromFile(const std::string& path, Schematic& out, std::string& error) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) {
        error = "Failed to open schematic file: " + path;
        return false;
    }
    const auto sz = static_cast<size_t>(in.tellg());
    in.seekg(0, std::ios::beg);
    std::vector<uint8_t> buf(sz);
    if (sz > 0 && !in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(sz))) {
        error = "Failed to read schematic file: " + path;
        return false;
    }
    return loadFromMemory(buf.data(), buf.size(), path, out, error);
}

bool SchematicLoader::loadFromMemory(const uint8_t* data, size_t size, const std::string& filenameHint,
                                     Schematic& out, std::string& error) {
    try {
        std::string rootName;
        auto root = nbt::parseNbt(data, size, &rootName);
        if (!root || !root->isCompound()) {
            error = "Invalid root NBT compound";
            return false;
        }
        out = Schematic{};
        if (root->get("Regions")) {
            if (!parseLitematic(root, out, error)) return false;
        } else if (root->get("Width") && root->get("BlockData")) {
            if (!parseSpongeSchem(root, out, error)) return false;
        } else {
            error = "Unsupported schematic format (expected .litematic or .schem)";
            return false;
        }
        if (out.name.empty()) {
            auto slash = filenameHint.find_last_of("/\\");
            out.name = (slash == std::string::npos) ? filenameHint : filenameHint.substr(slash + 1);
        }
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
}

} // namespace litematica
