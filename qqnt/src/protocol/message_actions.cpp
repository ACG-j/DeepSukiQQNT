module deepsuki.qqnt.protocol.message_codec;
import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.oidb;

namespace deepsuki::qqnt::protocol {

namespace {

using codec::ProtoWriter;

}  // namespace

std::vector<std::uint8_t> buildGroupRecallMsgRequest(
    std::uint64_t groupUin,
    std::uint64_t sequence,
    std::uint32_t random) {
    ProtoWriter req;
    req.varintField(1, 1);
    req.varintField(2, groupUin);
    req.nestedField(
        3,
        [&](ProtoWriter& f3) {
            f3.varintField(1, sequence);
            if (random != 0) {
                f3.varintField(2, random);
            }
            f3.varintField(3, 0);
        },
        true);
    req.nestedField(
        4,
        [](ProtoWriter& f4) {
            f4.varintField(1, 0);
        },
        true);
    return req.take();
}

std::vector<std::uint8_t> buildC2CRecallMsgRequest(
    std::string_view targetUid,
    std::uint64_t sequence,
    std::uint32_t random,
    std::uint32_t timestamp,
    std::uint64_t clientSequence) {
    ProtoWriter req;
    req.varintField(1, 1);
    req.stringField(3, targetUid);
    req.nestedField(
        4,
        [&](ProtoWriter& info) {
            info.varintField(1, sequence);
            info.varintField(2, random);
            info.varintField(3, (0x01000000ULL << 32) | static_cast<std::uint64_t>(random));
            info.varintField(4, timestamp);
            info.varintField(5, 0);
            info.varintField(6, clientSequence);
        },
        true);
    req.nestedField(
        5,
        [](ProtoWriter& settings) {
            settings.boolField(1, false);
            settings.boolField(2, false);
        },
        true);
    req.boolField(6, false);
    return req.take();
}

std::vector<std::uint8_t> buildSetEssenceOidb(
    std::uint64_t groupUin,
    std::uint64_t sequence,
    std::uint32_t random,
    bool enable) {
    constexpr std::uint32_t kCmdEssence = 0xeac;
    ProtoWriter body;
    body.varintField(1, groupUin);
    body.varintField(2, sequence);
    body.varintField(3, random);
    return encodeOidb(kCmdEssence, enable ? 1U : 2U, body.data());
}

std::expected<void, std::string> parseSetEssenceOidb(std::span<const std::uint8_t> oidbPayload) {
    auto oidb = decodeOidb(oidbPayload);
    if (!oidb.has_value()) {
        return std::unexpected(oidb.error());
    }
    if (oidb->result != 0) {
        return std::unexpected(
            "OidbSvcTrpcTcp.0xeac failed with result " + std::to_string(oidb->result) +
            (oidb->message.empty() ? "" : ": " + oidb->message));
    }
    return {};
}

std::vector<std::uint8_t> buildGroupReadReportRequest(
    std::uint64_t groupUin,
    std::uint64_t startSequence) {
    // Verified against LagrangeDev/acidify SsoReadedReport.kt
    ProtoWriter req;
    req.nestedField(
        1,
        [&](ProtoWriter& group) {
            group.varintField(1, groupUin);
            group.varintField(2, startSequence);
        },
        true);
    return req.take();
}

std::vector<std::uint8_t> buildC2CReadReportRequest(
    std::string_view targetUid,
    std::uint64_t startSequence,
    std::uint64_t timestamp) {
    // Verified against LagrangeDev/acidify SsoReadedReport.kt
    ProtoWriter req;
    req.nestedField(
        2,
        [&](ProtoWriter& c2c) {
            c2c.stringField(2, targetUid);
            c2c.varintField(3, timestamp);
            c2c.varintField(4, startSequence);
        },
        true);
    return req.take();
}

}  // namespace deepsuki::qqnt::protocol
