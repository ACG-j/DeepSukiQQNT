module;
#include <cstdint>
#include <span>

export module deepsuki.qqnt.protocol.proto_fields;
import deepsuki.qqnt.codec.mini_proto;

export namespace deepsuki::qqnt::protocol::proto_fields {

using ProtoWireType = std::uint32_t;
namespace Wire {
inline constexpr std::uint32_t Varint = 0;
inline constexpr std::uint32_t LengthDelimited = 2;
inline constexpr std::uint32_t Fixed32 = 5;
}  // namespace Wire

// The handler consumes each field synchronously, including unknown fields.
template <typename Fn>
void visitFields(std::span<const std::uint8_t> data, Fn&& handler) {
    codec::ProtoReader reader(data);
    std::uint32_t field = 0;
    ProtoWireType wireType = Wire::Varint;
    while (!reader.done() && reader.nextField(field, wireType)) {
        handler(reader, field, wireType);
    }
}

}  // namespace deepsuki::qqnt::protocol::proto_fields
