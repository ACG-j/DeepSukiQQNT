#ifdef DEEPSUKI_QQNT_MODULES
module;
#include <version> // Feature-test macros are not exported by import std.

module deepsuki.qqnt.codec.mini_proto;
import std;
#else
#include "deepsuki/qqnt/codec/mini_proto.hpp"
#endif

namespace deepsuki::qqnt::codec {

void ProtoWriter::tag(std::uint32_t field, std::uint32_t wireType) {
    varint((static_cast<std::uint64_t>(field) << 3) | wireType);
}

void ProtoWriter::varint(std::uint64_t value) {
    while (true) {
        auto byte = static_cast<std::uint8_t>(value & 0x7F);
        value >>= 7;
        if (value != 0) {
            buf_.push_back(byte | 0x80);
        } else {
            buf_.push_back(byte);
            break;
        }
    }
}

void ProtoWriter::varintField(std::uint32_t field, std::uint64_t value) {
    tag(field, 0);
    varint(value);
}

void ProtoWriter::varintFieldIfNonZero(std::uint32_t field, std::uint64_t value) {
    if (value != 0) {
        varintField(field, value);
    }
}

void ProtoWriter::signedVarintField(std::uint32_t field, std::int64_t value) {
    varintField(field, static_cast<std::uint64_t>(value));
}

void ProtoWriter::boolField(std::uint32_t field, bool value) {
    varintField(field, value ? 1ULL : 0ULL);
}

void ProtoWriter::boolFieldIfTrue(std::uint32_t field, bool value) {
    if (value) {
        varintField(field, 1ULL);
    }
}

void ProtoWriter::fixed32Field(std::uint32_t field, std::uint32_t value) {
    tag(field, 5);
    buf_.push_back(static_cast<std::uint8_t>(value & 0xFF));
    buf_.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
    buf_.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFF));
    buf_.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFF));
}

void ProtoWriter::fixed64Field(std::uint32_t field, std::uint64_t value) {
    tag(field, 1);
    for (int i = 0; i < 8; ++i) {
        buf_.push_back(static_cast<std::uint8_t>((value >> (i * 8)) & 0xFF));
    }
}

void ProtoWriter::bytesField(std::uint32_t field, std::span<const std::uint8_t> data) {
    if (data.empty()) {
        return;
    }
    messageField(field, data);
}

void ProtoWriter::stringField(std::uint32_t field, std::string_view s) {
    bytesField(field, std::span<const std::uint8_t>(
                          reinterpret_cast<const std::uint8_t*>(s.data()), s.size()));
}

void ProtoWriter::messageField(std::uint32_t field, std::span<const std::uint8_t> data) {
    tag(field, 2);
    varint(data.size());
    buf_.insert(buf_.end(), data.begin(), data.end());
}

void ProtoWriter::stringFieldAlways(std::uint32_t field, std::string_view s) {
    messageField(field, std::span<const std::uint8_t>(
                            reinterpret_cast<const std::uint8_t*>(s.data()), s.size()));
}

bool ProtoReader::nextField(std::uint32_t& field, std::uint32_t& wireType) {
    if (failed_ || done()) return false;
    constexpr std::uint64_t kMaxFieldNumber = (1ULL << 29) - 1;
    const auto start = pos_;
    std::uint64_t key = 0;
    if (!readVarint(key) || (key >> 3) == 0 || (key >> 3) > kMaxFieldNumber) {
        pos_ = start;
        return reject();
    }
    field = static_cast<std::uint32_t>(key >> 3);
    wireType = static_cast<std::uint32_t>(key & 7);
    return true;
}

bool ProtoReader::readVarint(std::uint64_t& value) {
    if (failed_) return false;
    auto cursor = pos_;
    std::uint64_t decoded = 0;
    for (unsigned shift = 0; shift <= 63 && cursor < data_.size(); shift += 7) {
#if defined(__cpp_lib_span) && __cpp_lib_span >= 202311L
        // Keep the loop's length check in both dialects; malformed input
        // returns false, never an exception. at() reinforces the invariant.
        const auto byte = data_.at(cursor++);
#else
        const auto byte = data_[cursor++];
#endif
        // The tenth octet has room for only one value bit and no continuation.
        if (shift == 63 && byte > 1) return reject();
        decoded |= static_cast<std::uint64_t>(byte & 0x7F) << shift;
        if ((byte & 0x80) == 0) {
            value = decoded;
            pos_ = cursor;
            return true;
        }
    }
    return reject();
}

bool ProtoReader::readBytes(std::span<const std::uint8_t>& out) {
    const auto start = pos_;
    std::uint64_t len = 0;
    if (!readVarint(len) || len > data_.size() - pos_) {
        pos_ = start;
        return reject();
    }
    out = data_.subspan(pos_, static_cast<std::size_t>(len));
    pos_ += static_cast<std::size_t>(len);
    return true;
}

bool ProtoReader::readString(std::string& out) {
    std::span<const std::uint8_t> bytes;
    if (!readBytes(bytes)) {
        return false;
    }
    out.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return true;
}

bool ProtoReader::readBytesVec(std::vector<std::uint8_t>& out) {
    std::span<const std::uint8_t> bytes;
    if (!readBytes(bytes)) {
        return false;
    }
    out.assign(bytes.begin(), bytes.end());
    return true;
}

bool ProtoReader::readBool(bool& out) {
    std::uint64_t v = 0;
    if (!readVarint(v)) return false;
    out = v != 0;
    return true;
}

bool ProtoReader::readU32(std::uint32_t& out) {
    std::uint64_t v = 0;
    if (!readVarint(v)) return false;
    out = static_cast<std::uint32_t>(v);
    return true;
}

bool ProtoReader::readI32(std::int32_t& out) {
    std::uint64_t v = 0;
    if (!readVarint(v)) return false;
    out = static_cast<std::int32_t>(static_cast<std::uint32_t>(v));
    return true;
}

bool ProtoReader::readU64(std::uint64_t& out) {
    return readVarint(out);
}

bool ProtoReader::readI64(std::int64_t& out) {
    std::uint64_t v = 0;
    if (!readVarint(v)) return false;
    out = static_cast<std::int64_t>(v);
    return true;
}

bool ProtoReader::readFixed32(std::uint32_t& out) {
    if (failed_ || data_.size() - pos_ < 4) return reject();
    out = static_cast<std::uint32_t>(data_[pos_]) |
          (static_cast<std::uint32_t>(data_[pos_ + 1]) << 8) |
          (static_cast<std::uint32_t>(data_[pos_ + 2]) << 16) |
          (static_cast<std::uint32_t>(data_[pos_ + 3]) << 24);
    pos_ += 4;
    return true;
}

bool ProtoReader::readFixed64(std::uint64_t& out) {
    if (failed_ || data_.size() - pos_ < 8) return reject();
    out = 0;
    for (int i = 0; i < 8; ++i) {
        out |= static_cast<std::uint64_t>(data_[pos_ + static_cast<std::size_t>(i)]) << (i * 8);
    }
    pos_ += 8;
    return true;
}

bool ProtoReader::skipField(std::uint32_t wireType) {
    if (failed_) return false;
    switch (wireType) {
        case 0: {
            std::uint64_t ignored = 0;
            return readVarint(ignored);
        }
        case 1: {
            if (data_.size() - pos_ < 8) {
                return reject();
            }
            pos_ += 8;
            return true;
        }
        case 2: {
            std::span<const std::uint8_t> ignored;
            return readBytes(ignored);
        }
        case 5: {
            if (data_.size() - pos_ < 4) {
                return reject();
            }
            pos_ += 4;
            return true;
        }
        default:
            return reject();
    }
}

} // namespace deepsuki::qqnt::codec
