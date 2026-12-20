module deepsuki.qqnt.protocol.account_ext;
import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.oidb;
import deepsuki.qqnt.protocol.proto_fields;

namespace deepsuki::qqnt::protocol {
namespace {

using codec::ProtoReader;
using codec::ProtoWriter;
using proto_fields::visitFields;
namespace Wire = proto_fields::Wire;

std::string toLowerAscii(std::string_view input) {
    std::string out(input);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return out;
}

}  // namespace

std::vector<std::uint8_t> buildUnidirectionalFriendListOidb(
    std::uint64_t selfUin,
    std::uint32_t limit) {
    const std::string jsonBody =
        "{\"uint64_uin\":\"" + std::to_string(selfUin) +
        "\",\"uint64_top\":0,\"uint32_req_num\":" + std::to_string(limit) +
        ",\"bytes_cookies\":\"\"}";
    ProtoWriter body;
    body.stringField(3, jsonBody);
    return encodeOidb(0xe17, 0, body.data());
}

std::expected<std::string, std::string> parseUnidirectionalFriendListOidb(
    std::span<const std::uint8_t> oidbPayload) {
    auto env = checkSimpleOidb(oidbPayload, kCmdUnidirectionalFriendList);
    if (!env.has_value()) return std::unexpected(env.error());
    std::string jsonBody;
    visitFields(env->body, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 3 && wt == Wire::LengthDelimited) {
            (void)reader.readString(jsonBody);
        } else {
            (void)reader.skipField(wt);
        }
    });
    if (jsonBody.empty()) {
        return std::unexpected(std::string("unidirectional friend list response body is empty"));
    }
    return jsonBody;
}

std::string pttTransCommand(bool isGroup) {
    return isGroup ? "pttTrans.TransGroupPttReq" : "pttTrans.TransC2CPttReq";
}

std::vector<std::uint8_t> buildPttTransReq(const PttTransRequest& req) {
    const std::string md5Lower = toLowerAscii(req.md5Hex);
    ProtoWriter out;
    out.varintField(1, req.isGroup ? 1U : 2U);
    if (req.isGroup) {
        out.nestedField(
            2,
            [&](ProtoWriter& item) {
                item.varintField(1, req.msgId);
                item.varintField(2, req.senderUin);
                item.varintField(3, req.peerUin);
                if (req.fileId != 0) item.varintField(4, req.fileId);
                if (!md5Lower.empty()) item.stringField(5, md5Lower);
                item.varintField(6, req.duration);
                item.varintField(7, req.fileSize);
                item.varintField(8, req.format);
                if (!req.uuid.empty()) item.stringField(9, req.uuid);
            },
            true);
    } else {
        out.nestedField(
            3,
            [&](ProtoWriter& item) {
                item.varintField(1, req.msgId);
                item.varintField(2, req.senderUin);
                item.varintField(3, req.peerUin);
                if (!req.uuid.empty()) item.stringField(4, req.uuid);
                item.varintField(5, req.duration);
                item.varintField(6, req.fileSize);
                item.varintField(7, req.format);
                if (!md5Lower.empty()) item.stringField(9, md5Lower);
            },
            true);
    }
    return out.data();
}

std::expected<PttTransResult, std::string> parsePttTransResp(
    bool isGroup,
    std::span<const std::uint8_t> payload) {
    const std::uint32_t itemField = isGroup ? 2U : 3U;
    const std::uint32_t textField = isGroup ? 9U : 8U;
    PttTransResult result;
    visitFields(payload, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == itemField && wt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> item;
            if (!reader.readBytes(item)) return;
            visitFields(item, [&](ProtoReader& ir, std::uint32_t inf, std::uint32_t iwt) {
                if (inf == 2 && iwt == Wire::Varint) {
                    (void)ir.readU32(result.errCode);
                } else if (inf == textField && iwt == Wire::LengthDelimited) {
                    (void)ir.readString(result.text);
                } else {
                    (void)ir.skipField(iwt);
                }
            });
        } else {
            (void)reader.skipField(wt);
        }
    });
    if (result.errCode != 0) {
        return std::unexpected("pttTrans failed with errCode " + std::to_string(result.errCode));
    }
    return result;
}

PttTransPushData parsePttTransPush(std::span<const std::uint8_t> payload) {
    PttTransPushData out;
    visitFields(payload, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 2 && wt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> item;
            if (!reader.readBytes(item)) return;
            visitFields(item, [&](ProtoReader& ir, std::uint32_t inf, std::uint32_t iwt) {
                if (inf == 1 && iwt == Wire::Varint) {
                    (void)ir.readU64(out.msgId);
                } else if (inf == 8 && iwt == Wire::LengthDelimited) {
                    (void)ir.readString(out.text);
                } else {
                    (void)ir.skipField(iwt);
                }
            });
        } else {
            (void)reader.skipField(wt);
        }
    });
    return out;
}

std::vector<std::uint8_t> buildGroupAvatarExtra(std::uint64_t groupUin) {
    ProtoWriter out;
    out.varintField(1, 101);
    out.varintField(2, groupUin);
    out.nestedField(3, [](ProtoWriter& f3) { f3.varintField(1, 1); }, true);
    out.varintField(5, 3);
    out.varintField(6, 1);
    return out.data();
}

std::vector<std::uint8_t> buildSetProfileOidb(
    std::uint64_t uin,
    const ProfileUpdate& update) {
    ProtoWriter body;
    body.varintField(1, uin);
    auto writeStrItem = [&](std::uint32_t fieldId, const std::string& val) {
        body.nestedField(
            2,
            [&](ProtoWriter& item) {
                item.varintField(1, fieldId);
                item.stringField(2, val);
            },
            true);
    };
    if (update.nickname.has_value()) writeStrItem(20002, *update.nickname);
    if (update.personalNote.has_value()) writeStrItem(102, *update.personalNote);
    if (update.sex.has_value()) {
        body.nestedField(
            3,
            [&](ProtoWriter& item) {
                item.varintField(1, 20009);
                item.varintField(2, *update.sex);
            },
            true);
    }
    return encodeOidb(0x112a, 2, body.data());
}

}  // namespace deepsuki::qqnt::protocol
