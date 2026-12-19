module;
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

export module deepsuki.qqnt.protocol.long_msg;
import deepsuki.qqnt.protocol.message_types;

export namespace deepsuki::qqnt::protocol {

[[nodiscard]] std::vector<std::uint8_t> gzipCompress(std::span<const std::uint8_t> data);
[[nodiscard]] std::expected<std::vector<std::uint8_t>, std::string> gzipDecompress(
    std::span<const std::uint8_t> data);

[[nodiscard]] std::vector<std::uint8_t> buildLongMsgSendRequest(
    bool isGroup,
    std::string_view peerUid,
    std::uint64_t groupUin,
    std::span<const ForwardNode> nodes,
    std::uint32_t platform);

[[nodiscard]] std::expected<std::string, std::string> parseLongMsgSendResponse(
    std::span<const std::uint8_t> payload);

[[nodiscard]] std::vector<std::uint8_t> buildLongMsgRecvRequest(
    bool isGroup,
    std::string_view peerUid,
    std::string_view resId);

[[nodiscard]] std::expected<std::vector<BotMessage>, std::string> parseLongMsgRecvResponse(
    std::span<const std::uint8_t> payload,
    std::uint64_t selfUin = 0);

[[nodiscard]] std::vector<std::uint8_t> buildForwardRichMsgElem(
    std::string_view resId,
    std::span<const std::string> previews);

}  // namespace deepsuki::qqnt::protocol
