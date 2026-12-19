module deepsuki.qqnt.protocol.contact_services;
import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.contact_fs_oidb_reply;
import deepsuki.qqnt.protocol.oidb;
import deepsuki.qqnt.protocol.proto_fields;

namespace deepsuki::qqnt::protocol {
namespace {

using codec::ProtoReader;
using codec::ProtoWriter;
using proto_fields::visitFields;

namespace Wire = proto_fields::Wire;

constexpr std::uint32_t kCmdFetchFriendRequests = 0x5cf;
constexpr std::uint32_t kSvcFetchFriendRequests = 11;

}  // namespace

std::vector<std::uint8_t> buildFetchFriendRequestsOidb(std::string_view selfUid, std::uint32_t requestCount) {
    ProtoWriter body;
    body.varintField(1, 1);
    body.varintField(3, 6);
    body.stringField(4, selfUid);
    body.varintField(6, requestCount);
    body.varintField(8, 2);
    body.varintField(12, 1);
    body.varintField(22, 1);

    return encodeOidb(kCmdFetchFriendRequests, kSvcFetchFriendRequests, body.data());
}

std::expected<std::vector<BotFriendRequest>, std::string> parseFetchFriendRequestsOidb(
    std::span<const std::uint8_t> oidbPayload) {
    auto body = contact_fs_oidb_reply::readSuccessfulBody(oidbPayload, "OidbSvcTrpcTcp.0x5cf_11");
    if (!body.has_value()) {
        return std::unexpected(body.error());
    }

    std::vector<BotFriendRequest> requests;
    bool hasSuccessRead = false;
    visitFields(*body, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 3 && wt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> successSpan;
            if (!reader.readBytes(successSpan)) {
                return;
            }
            hasSuccessRead = true;
            visitFields(successSpan, [&](ProtoReader& sr, std::uint32_t sf, std::uint32_t swt) {
                if (sf == 7 && swt == Wire::LengthDelimited) {
                    std::span<const std::uint8_t> itemSpan;
                    if (!sr.readBytes(itemSpan)) {
                        return;
                    }
                    std::string selfUid;
                    std::string friendUid;
                    bool isInitiator = false;
                    BotFriendRequest req;
                    visitFields(itemSpan, [&](ProtoReader& ir, std::uint32_t infField, std::uint32_t iwt) {
                        if (infField == 1 && iwt == Wire::LengthDelimited) {
                            (void)ir.readString(selfUid);
                        } else if (infField == 2 && iwt == Wire::LengthDelimited) {
                            (void)ir.readString(friendUid);
                        } else if (infField == 3 && iwt == Wire::Varint) {
                            (void)ir.readU32(req.state);
                        } else if (infField == 4 && iwt == Wire::Varint) {
                            (void)ir.readU64(req.timestamp);
                        } else if (infField == 5 && iwt == Wire::LengthDelimited) {
                            (void)ir.readString(req.message);
                        } else if (infField == 6 && iwt == Wire::LengthDelimited) {
                            (void)ir.readString(req.source);
                        } else if (infField == 20 && iwt == Wire::Varint) {
                            (void)ir.readBool(isInitiator);
                        } else {
                            (void)ir.skipField(iwt);
                        }
                    });
                    if (isInitiator) {
                        req.initiatorUid = std::move(selfUid);
                        req.targetUid = std::move(friendUid);
                    } else {
                        req.initiatorUid = std::move(friendUid);
                        req.targetUid = std::move(selfUid);
                    }
                    requests.push_back(std::move(req));
                } else {
                    (void)sr.skipField(swt);
                }
            });
        } else {
            (void)reader.skipField(wt);
        }
    });

    if (!hasSuccessRead && requests.empty()) {
        return std::unexpected("Friend request list was not returned in 0x5cf_11");
    }
    return requests;
}

}  // namespace deepsuki::qqnt::protocol
