#include "nbt.hpp"
#include <zlib.h>
#include <fstream>
#include <stdexcept>

namespace litematica::nbt {

namespace {

class ByteReader {
public:
    ByteReader(const uint8_t* data, size_t size) : data_(data), size_(size) {}

    uint8_t readU8() {
        ensure(1);
        return data_[pos_++];
    }
    int8_t readI8() { return static_cast<int8_t>(readU8()); }

    uint16_t readU16BE() {
        ensure(2);
        uint16_t v = (static_cast<uint16_t>(data_[pos_]) << 8) |
                     static_cast<uint16_t>(data_[pos_ + 1]);
        pos_ += 2;
        return v;
    }
    int16_t readI16BE() { return static_cast<int16_t>(readU16BE()); }

    uint32_t readU32BE() {
        ensure(4);
        uint32_t v = (static_cast<uint32_t>(data_[pos_]) << 24) |
                     (static_cast<uint32_t>(data_[pos_ + 1]) << 16) |
                     (static_cast<uint32_t>(data_[pos_ + 2]) << 8) |
                     static_cast<uint32_t>(data_[pos_ + 3]);
        pos_ += 4;
        return v;
    }
    int32_t readI32BE() { return static_cast<int32_t>(readU32BE()); }

    uint64_t readU64BE() {
        uint64_t hi = readU32BE();
        uint64_t lo = readU32BE();
        return (hi << 32) | lo;
    }
    int64_t readI64BE() { return static_cast<int64_t>(readU64BE()); }

    float readF32BE() {
        uint32_t u = readU32BE();
        float f = 0.0f;
        std::memcpy(&f, &u, sizeof(f));
        return f;
    }

    double readF64BE() {
        uint64_t u = readU64BE();
        double d = 0.0;
        std::memcpy(&d, &u, sizeof(d));
        return d;
    }

    std::string readString() {
        uint16_t len = readU16BE();
        ensure(len);
        std::string s(reinterpret_cast<const char*>(data_ + pos_), len);
        pos_ += len;
        return s;
    }

private:
    void ensure(size_t n) const {
        if (pos_ + n > size_) {
            throw std::runtime_error("Unexpected EOF while parsing NBT");
        }
    }
    const uint8_t* data_;
    size_t size_;
    size_t pos_ = 0;
};

TagPtr readPayload(ByteReader& r, TagType type, int depth) {
    if (depth > 512) {
        throw std::runtime_error("NBT nesting depth exceeded 512");
    }
    auto tag = std::make_shared<Tag>();
    tag->type = type;

    switch (type) {
        case TagType::End:
            break;
        case TagType::Byte:
            tag->value = r.readI8();
            break;
        case TagType::Short:
            tag->value = r.readI16BE();
            break;
        case TagType::Int:
            tag->value = r.readI32BE();
            break;
        case TagType::Long:
            tag->value = r.readI64BE();
            break;
        case TagType::Float:
            tag->value = r.readF32BE();
            break;
        case TagType::Double:
            tag->value = r.readF64BE();
            break;
        case TagType::ByteArray: {
            int32_t len = r.readI32BE();
            if (len < 0) throw std::runtime_error("Negative ByteArray length");
            std::vector<int8_t> arr(static_cast<size_t>(len));
            for (int32_t i = 0; i < len; ++i) arr[i] = r.readI8();
            tag->value = std::move(arr);
            break;
        }
        case TagType::String:
            tag->value = r.readString();
            break;
        case TagType::List: {
            ListTag list;
            list.element_type = static_cast<TagType>(r.readU8());
            int32_t len = r.readI32BE();
            if (len < 0) throw std::runtime_error("Negative List length");
            list.items.reserve(static_cast<size_t>(len));
            for (int32_t i = 0; i < len; ++i) {
                list.items.push_back(readPayload(r, list.element_type, depth + 1));
            }
            tag->value = std::move(list);
            break;
        }
        case TagType::Compound: {
            CompoundMap map;
            while (true) {
                auto childType = static_cast<TagType>(r.readU8());
                if (childType == TagType::End) break;
                std::string key = r.readString();
                map.emplace(std::move(key), readPayload(r, childType, depth + 1));
            }
            tag->value = std::move(map);
            break;
        }
        case TagType::IntArray: {
            int32_t len = r.readI32BE();
            if (len < 0) throw std::runtime_error("Negative IntArray length");
            std::vector<int32_t> arr(static_cast<size_t>(len));
            for (int32_t i = 0; i < len; ++i) arr[i] = r.readI32BE();
            tag->value = std::move(arr);
            break;
        }
        case TagType::LongArray: {
            int32_t len = r.readI32BE();
            if (len < 0) throw std::runtime_error("Negative LongArray length");
            std::vector<int64_t> arr(static_cast<size_t>(len));
            for (int32_t i = 0; i < len; ++i) arr[i] = r.readI64BE();
            tag->value = std::move(arr);
            break;
        }
        default:
            throw std::runtime_error("Unknown NBT tag type");
    }
    return tag;
}

} // namespace

std::vector<uint8_t> maybeGunzip(const uint8_t* data, size_t size) {
    if (size < 2) {
        return std::vector<uint8_t>(data, data + size);
    }
    const bool isGzip = (data[0] == 0x1F && data[1] == 0x8B);
    const bool isZlib = (data[0] == 0x78 && (data[1] == 0x01 || data[1] == 0x9C || data[1] == 0xDA));
    if (!isGzip && !isZlib) {
        return std::vector<uint8_t>(data, data + size);
    }

    z_stream zs{};
    zs.next_in = const_cast<Bytef*>(data);
    zs.avail_in = static_cast<uInt>(size);
    if (inflateInit2(&zs, 16 + MAX_WBITS) != Z_OK) {
        if (inflateInit(&zs) != Z_OK) {
            throw std::runtime_error("zlib inflateInit failed");
        }
    }

    std::vector<uint8_t> out;
    uint8_t buf[16384];
    int ret = Z_OK;
    do {
        zs.next_out = buf;
        zs.avail_out = sizeof(buf);
        ret = inflate(&zs, 0);
        if (out.size() < zs.total_out) {
            out.insert(out.end(), buf, buf + (zs.total_out - out.size()));
        }
    } while (ret == Z_OK);

    inflateEnd(&zs);
    if (ret != Z_STREAM_END) {
        throw std::runtime_error("zlib decompression failed");
    }
    return out;
}

TagPtr parseNbt(const uint8_t* data, size_t size, std::string* outRootName) {
    auto raw = maybeGunzip(data, size);
    ByteReader r(raw.data(), raw.size());
    auto rootType = static_cast<TagType>(r.readU8());
    if (rootType != TagType::Compound) {
        throw std::runtime_error("Root NBT tag must be TAG_Compound");
    }
    std::string rootName = r.readString();
    if (outRootName) *outRootName = rootName;
    return readPayload(r, TagType::Compound, 0);
}

} // namespace litematica::nbt
