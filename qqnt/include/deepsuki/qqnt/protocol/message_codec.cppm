module;
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

export module deepsuki.qqnt.protocol.message_codec;
export import deepsuki.qqnt.protocol.message_types;
export import deepsuki.qqnt.protocol.push_events;

export namespace deepsuki::qqnt::protocol {

struct OutboundMessageTarget {
    ChatType chatType{ChatType::Group};
    std::uint64_t groupUin{0};
    std::uint64_t peerUin{0};
    std::string peerUid;
};

// MessageSvc.PbSendMsg
[[nodiscard]] std::vector<std::uint8_t> buildSendMsgRequest(
    const OutboundMessageTarget& target,
    std::span<const MessageSegment> segments,
    std::uint64_t clientSequence,
    std::uint32_t random);

[[nodiscard]] std::expected<SendMessageResult, std::string> parseSendMsgResponse(
    std::span<const std::uint8_t> payload);

// CommonMessage & OlPushService.MsgPush
[[nodiscard]] std::expected<BotMessage, std::string> parseCommonMessage(
    std::span<const std::uint8_t> commonMessagePayload,
    std::uint64_t selfUin = 0);

[[nodiscard]] std::expected<PushEvent, std::string> parseMsgPush(
    std::span<const std::uint8_t> msgPushPayload,
    std::uint64_t selfUin = 0);

struct ParsedMsgPushPacket {
    std::expected<PushEvent, std::string> event{
        std::unexpected(std::string("MsgPush not parsed"))};
    std::uint32_t pushFlag{0};
    std::vector<std::uint8_t> pushToken;
};

[[nodiscard]] ParsedMsgPushPacket parseMsgPushPacket(
    std::span<const std::uint8_t> msgPushPayload,
    std::uint64_t selfUin = 0);

// trpc.msg.olpush.OlPushService.SsoPushAck
[[nodiscard]] std::vector<std::uint8_t> buildSsoPushAckRequest(
    std::span<const std::uint8_t> pushToken);

// Single Elem encode helper
[[nodiscard]] std::vector<std::vector<std::uint8_t>> encodeSegmentElems(
    const MessageSegment& segment,
    bool isGroup);

// History fetching
[[nodiscard]] std::vector<std::uint8_t> buildGetGroupMsgRequest(
    std::uint64_t groupUin,
    std::uint64_t startSequence,
    std::uint64_t endSequence,
    std::uint32_t filter = 1);
[[nodiscard]] std::expected<std::vector<BotMessage>, std::string> parseGetGroupMsgResponse(
    std::span<const std::uint8_t> payload,
    std::uint64_t selfUin = 0);

[[nodiscard]] std::vector<std::uint8_t> buildGetC2CMsgRequest(
    std::string_view peerUid,
    std::uint64_t startSequence,
    std::uint64_t endSequence,
    std::optional<std::uint64_t> peerUin = std::nullopt);
[[nodiscard]] std::expected<std::vector<BotMessage>, std::string> parseGetC2CMsgResponse(
    std::span<const std::uint8_t> payload,
    std::uint64_t selfUin = 0);

[[nodiscard]] std::vector<std::uint8_t> buildGetRoamMsgRequest(
    std::string_view peerUid,
    std::uint32_t time,
    std::uint32_t count = 20,
    std::uint32_t direction = 2);
[[nodiscard]] std::expected<std::vector<BotMessage>, std::string> parseGetRoamMsgResponse(
    std::span<const std::uint8_t> payload,
    std::uint64_t selfUin = 0);

// Recall (trpc.msg.msg_svc.MsgService.SsoGroupRecallMsg / SsoC2CRecallMsg)
[[nodiscard]] std::vector<std::uint8_t> buildGroupRecallMsgRequest(
    std::uint64_t groupUin,
    std::uint64_t sequence,
    std::uint32_t random = 0);
[[nodiscard]] std::vector<std::uint8_t> buildC2CRecallMsgRequest(
    std::string_view targetUid,
    std::uint64_t sequence,
    std::uint32_t random,
    std::uint32_t timestamp,
    std::uint64_t clientSequence);

// Essence messages (OidbSvcTrpcTcp.0xeac_1 / 0xeac_2)
[[nodiscard]] std::vector<std::uint8_t> buildSetEssenceOidb(
    std::uint64_t groupUin,
    std::uint64_t sequence,
    std::uint32_t random,
    bool enable);
[[nodiscard]] std::expected<void, std::string> parseSetEssenceOidb(
    std::span<const std::uint8_t> oidbPayload);

// Read receipts (trpc.msg.msg_svc.MsgService.SsoReadedReport)
[[nodiscard]] std::vector<std::uint8_t> buildGroupReadReportRequest(
    std::uint64_t groupUin,
    std::uint64_t startSequence);
[[nodiscard]] std::vector<std::uint8_t> buildC2CReadReportRequest(
    std::string_view targetUid,
    std::uint64_t startSequence,
    std::uint64_t timestamp = 0);

}  // namespace deepsuki::qqnt::protocol
