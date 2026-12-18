#pragma once

#include "deepsuki/qqnt/codec/service_frame.hpp"
#include "deepsuki/qqnt/codec/sso.hpp"

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>
#include "deepsuki/qqnt/codec/wire.hpp"

namespace deepsuki::qqnt::messaging_test {

inline std::vector<uint8_t> buildSsoReplyFrame(
    int32_t seq,
    std::string_view cmd,
    int32_t retcode,
    std::string_view extra,
    std::span<const uint8_t> body,
    std::span<const uint8_t, 16> d2Key,
    std::string_view uin = "10001") {
    codec::Writer head;
    head.i32(seq);
    head.i32(retcode);
    head.pref32Incl(std::span<const uint8_t>(
        reinterpret_cast<const uint8_t*>(extra.data()), extra.size()));
    head.pref32Incl(std::span<const uint8_t>(
        reinterpret_cast<const uint8_t*>(cmd.data()), cmd.size()));
    head.pref32Incl({});
    head.i32(0);
    head.pref32Incl({});

    const auto sso = codec::buildSsoFrame(head.data(), body);
    return codec::buildServiceFrame(
        codec::ServiceProtocol::Protocol12, codec::EncryptType::D2Key, uin, seq, sso, d2Key, {});
}

} // namespace deepsuki::qqnt::messaging_test
