#pragma once

#include <cstdint>
#include <span>
#include "deepsuki/qqnt/codec/mini_proto.hpp"

namespace deepsuki::qqnt::protocol::proto_fields {

using ProtoWireType = uint32_t;
namespace Wire {
inline constexpr uint32_t Varint = 0;
inline constexpr uint32_t LengthDelimited = 2;
}  // namespace Wire

// The handler consumes each field synchronously, including unknown fields.
template <typename Fn>
void visitFields(std::span<const uint8_t> data, Fn&& handler) {
    codec::ProtoReader reader(data);
    uint32_t field = 0;
    ProtoWireType wireType = Wire::Varint;
    while (!reader.done() && reader.nextField(field, wireType)) {
        handler(reader, field, wireType);
    }
}

}  // namespace deepsuki::qqnt::protocol::proto_fields
