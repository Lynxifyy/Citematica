#pragma once

#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace litematica::nbt {

enum class TagType : uint8_t {
    End = 0,
    Byte = 1,
    Short = 2,
    Int = 3,
    Long = 4,
    Float = 5,
    Double = 6,
    ByteArray = 7,
    String = 8,
    List = 9,
    Compound = 10,
    IntArray = 11,
    LongArray = 12,
};

struct Tag;
using TagPtr = std::shared_ptr<Tag>;
using CompoundMap = std::unordered_map<std::string, TagPtr>;

struct ListTag {
    TagType element_type = TagType::End;
    std::vector<TagPtr> items;
};

struct Tag {
    TagType type = TagType::End;
    std::variant<
        std::monostate,
        int8_t,
        int16_t,
        int32_t,
        int64_t,
        float,
        double,
        std::vector<int8_t>,
        std::string,
        ListTag,
        CompoundMap,
        std::vector<int32_t>,
        std::vector<int64_t>
    > value;

    bool isCompound() const { return type == TagType::Compound; }
    bool isList() const { return type == TagType::List; }

    const CompoundMap* asCompound() const {
        return std::get_if<CompoundMap>(&value);
    }
    const ListTag* asList() const {
        return std::get_if<ListTag>(&value);
    }
    std::string asString(const std::string& fallback = "") const {
        if (auto* p = std::get_if<std::string>(&value)) return *p;
        return fallback;
    }
    int32_t asInt(int32_t fallback = 0) const {
        if (auto* p = std::get_if<int32_t>(&value)) return *p;
        if (auto* p = std::get_if<int16_t>(&value)) return *p;
        if (auto* p = std::get_if<int8_t>(&value)) return *p;
        if (auto* p = std::get_if<int64_t>(&value)) return static_cast<int32_t>(*p);
        return fallback;
    }
    int64_t asLong(int64_t fallback = 0) const {
        if (auto* p = std::get_if<int64_t>(&value)) return *p;
        if (auto* p = std::get_if<int32_t>(&value)) return *p;
        return fallback;
    }
    const std::vector<int64_t>* asLongArray() const {
        return std::get_if<std::vector<int64_t>>(&value);
    }
    const std::vector<int8_t>* asByteArray() const {
        return std::get_if<std::vector<int8_t>>(&value);
    }

    TagPtr get(const std::string& key) const {
        if (auto* m = asCompound()) {
            auto it = m->find(key);
            if (it != m->end()) return it->second;
        }
        return nullptr;
    }
};

// Decompresses gzip/zlib data if compressed, otherwise returns input as-is.
std::vector<uint8_t> maybeGunzip(const uint8_t* data, size_t size);

// Parses a root NBT compound from raw or gzipped bytes.
TagPtr parseNbt(const uint8_t* data, size_t size, std::string* outRootName = nullptr);

} // namespace litematica::nbt
