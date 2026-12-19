module deepsuki.qqnt.protocol.message_codec;
import std;
import :common_message;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.proto_fields;

namespace deepsuki::qqnt::protocol {

namespace {

using codec::ProtoReader;
using codec::ProtoWriter;
using proto_fields::ProtoWireType;
using proto_fields::visitFields;
namespace Wire = proto_fields::Wire;
using message_detail::parseCommonMessageInternal;

}  // namespace

std::vector<std::uint8_t> buildGetGroupMsgRequest(
    std::uint64_t groupUin,
    std::uint64_t startSequence,
    std::uint64_t endSequence,
    std::uint32_t filter) {
    ProtoWriter req;
    req.nestedField(
        1,
        [&](ProtoWriter& info) {
            info.varintField(1, groupUin);
            info.varintField(2, startSequence);
            info.varintField(3, endSequence);
        },
        true);
    req.varintField(2, filter);
    return req.take();
}

std::expected<std::vector<BotMessage>, std::string> parseGetGroupMsgResponse(
    std::span<const std::uint8_t> payload,
    std::uint64_t selfUin) {
    std::uint32_t outerRet = 0;
    std::string outerErr;
    std::span<const std::uint8_t> bodySpan;
    visitFields(payload, [&](ProtoReader& reader, std::uint32_t field, ProtoWireType wt) {
        if (field == 1 && wt == Wire::Varint) {
            (void)reader.readU32(outerRet);
        } else if (field == 2 && wt == Wire::LengthDelimited) {
            (void)reader.readString(outerErr);
        } else if (field == 3 && wt == Wire::LengthDelimited) {
            (void)reader.readBytes(bodySpan);
        } else {
            (void)reader.skipField(wt);
        }
    });
    if (outerRet != 0) {
        return std::unexpected("SsoGetGroupMsg error " + std::to_string(outerRet) + ": " + outerErr);
    }

    std::uint32_t bodyRet = 0;
    std::string bodyMsg;
    std::vector<BotMessage> messages;
    visitFields(bodySpan, [&](ProtoReader& br, std::uint32_t bf, ProtoWireType bwt) {
        if (bf == 1 && bwt == Wire::Varint) {
            (void)br.readU32(bodyRet);
        } else if (bf == 2 && bwt == Wire::LengthDelimited) {
            (void)br.readString(bodyMsg);
        } else if (bf == 6 && bwt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> msgSpan;
            if (br.readBytes(msgSpan)) {
                messages.push_back(parseCommonMessageInternal(msgSpan, selfUin));
            }
        } else {
            (void)br.skipField(bwt);
        }
    });
    if (bodyRet != 0) {
        return std::unexpected("SsoGetGroupMsg body error " + std::to_string(bodyRet) + ": " + bodyMsg);
    }
    return messages;
}

std::vector<std::uint8_t> buildGetC2CMsgRequest(
    std::string_view peerUid,
    std::uint64_t startSequence,
    std::uint64_t endSequence,
    std::optional<std::uint64_t> peerUin) {
    ProtoWriter req;
    if (peerUin.has_value()) {
        req.varintField(1, *peerUin);
    }
    req.stringField(2, peerUid);
    req.varintField(3, startSequence);
    req.varintField(4, endSequence);
    return req.take();
}

std::expected<std::vector<BotMessage>, std::string> parseGetC2CMsgResponse(
    std::span<const std::uint8_t> payload,
    std::uint64_t selfUin) {
    std::uint32_t ret = 0;
    std::string errMsg;
    std::vector<BotMessage> messages;
    visitFields(payload, [&](ProtoReader& reader, std::uint32_t field, ProtoWireType wt) {
        if (field == 1 && wt == Wire::Varint) {
            (void)reader.readU32(ret);
        } else if (field == 2 && wt == Wire::LengthDelimited) {
            (void)reader.readString(errMsg);
        } else if (field == 7 && wt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> msgSpan;
            if (reader.readBytes(msgSpan)) {
                messages.push_back(parseCommonMessageInternal(msgSpan, selfUin));
            }
        } else {
            (void)reader.skipField(wt);
        }
    });
    if (ret != 0) {
        return std::unexpected("SsoGetC2cMsg error " + std::to_string(ret) + ": " + errMsg);
    }
    return messages;
}

std::vector<std::uint8_t> buildGetRoamMsgRequest(
    std::string_view peerUid,
    std::uint32_t time,
    std::uint32_t count,
    std::uint32_t direction) {
    ProtoWriter req;
    req.stringField(1, peerUid);
    req.varintField(2, time);
    req.varintField(3, 0);
    req.varintField(4, count);
    req.varintField(5, direction);
    return req.take();
}

std::expected<std::vector<BotMessage>, std::string> parseGetRoamMsgResponse(
    std::span<const std::uint8_t> payload,
    std::uint64_t selfUin) {
    std::vector<BotMessage> messages;
    visitFields(payload, [&](ProtoReader& reader, std::uint32_t field, ProtoWireType wt) {
        if (field == 7 && wt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> msgSpan;
            if (reader.readBytes(msgSpan)) {
                messages.push_back(parseCommonMessageInternal(msgSpan, selfUin));
            }
        } else {
            (void)reader.skipField(wt);
        }
    });
    return messages;
}

}  // namespace deepsuki::qqnt::protocol
