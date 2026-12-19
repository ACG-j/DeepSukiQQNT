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

constexpr std::uint32_t kCmdFetchGroupNotifications = 0x10c0;
constexpr std::uint32_t kSvcFetchGroupNotificationsNormal = 1;
constexpr std::uint32_t kSvcFetchGroupNotificationsFiltered = 2;

constexpr std::uint32_t kCmdSetGroupNotification = 0x10c8;
constexpr std::uint32_t kSvcSetGroupNotification = 1;

BotGroupNotificationKind toGroupNotificationKind(std::uint64_t rawType) noexcept {
    switch (rawType) {
        case 1:
            return BotGroupNotificationKind::JoinRequest;
        case 3:
            return BotGroupNotificationKind::AdminSet;
        case 6:
        case 7:
            return BotGroupNotificationKind::Kick;
        case 13:
            return BotGroupNotificationKind::Quit;
        case 16:
            return BotGroupNotificationKind::AdminUnset;
        case 22:
            return BotGroupNotificationKind::InviteOther;
        default:
            return BotGroupNotificationKind::Unknown;
    }
}

}  // namespace

std::vector<std::uint8_t> buildFetchGroupNotificationsOidb(
    std::uint64_t count,
    std::uint64_t startSequence,
    bool filtered) {
    ProtoWriter body;
    body.varintField(1, count);
    if (startSequence != 0) {
        body.varintField(2, startSequence);
    }
    return encodeOidb(
        kCmdFetchGroupNotifications,
        filtered ? kSvcFetchGroupNotificationsFiltered : kSvcFetchGroupNotificationsNormal,
        body.data());
}

std::expected<std::vector<BotGroupNotification>, std::string> parseFetchGroupNotificationsOidb(
    std::span<const std::uint8_t> oidbPayload,
    bool filtered) {
    auto body = contact_fs_oidb_reply::readSuccessfulBody(oidbPayload, "OidbSvcTrpcTcp.0x10c0");
    if (!body.has_value()) {
        return std::unexpected(body.error());
    }

    std::vector<BotGroupNotification> list;
    visitFields(*body, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 1 && wt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> itemSpan;
            if (!reader.readBytes(itemSpan)) {
                return;
            }
            BotGroupNotification notif;
            notif.isFiltered = filtered;
            std::uint64_t rawType = 0;
            visitFields(itemSpan, [&](ProtoReader& nr, std::uint32_t nf, std::uint32_t nwt) {
                if (nf == 1 && nwt == Wire::Varint) {
                    (void)nr.readU64(notif.sequence);
                } else if (nf == 2 && nwt == Wire::Varint) {
                    (void)nr.readVarint(rawType);
                } else if (nf == 3 && nwt == Wire::Varint) {
                    (void)nr.readU32(notif.state);
                } else if (nf == 4 && nwt == Wire::LengthDelimited) {
                    std::span<const std::uint8_t> grp;
                    if (nr.readBytes(grp)) {
                        visitFields(grp, [&](ProtoReader& gr, std::uint32_t gf, std::uint32_t gwt) {
                            if (gf == 1 && gwt == Wire::Varint) {
                                (void)gr.readU64(notif.groupUin);
                            } else {
                                (void)gr.skipField(gwt);
                            }
                        });
                    }
                } else if ((nf == 5 || nf == 6 || nf == 7) && nwt == Wire::LengthDelimited) {
                    std::span<const std::uint8_t> user;
                    if (nr.readBytes(user)) {
                        std::string uid;
                        visitFields(user, [&](ProtoReader& ur, std::uint32_t uf, std::uint32_t uwt) {
                            if (uf == 1 && uwt == Wire::LengthDelimited) {
                                (void)ur.readString(uid);
                            } else {
                                (void)ur.skipField(uwt);
                            }
                        });
                        if (nf == 5) {
                            notif.targetUid = std::move(uid);
                        } else if (nf == 6) {
                            notif.initiatorUid = std::move(uid);
                        } else {
                            notif.operatorUid = std::move(uid);
                        }
                    }
                } else if (nf == 10 && nwt == Wire::LengthDelimited) {
                    (void)nr.readString(notif.comment);
                } else {
                    (void)nr.skipField(nwt);
                }
            });
            notif.subType = static_cast<std::uint32_t>(rawType);
            notif.kind = toGroupNotificationKind(rawType);
            list.push_back(std::move(notif));
        } else {
            (void)reader.skipField(wt);
        }
    });
    return list;
}

std::vector<std::uint8_t> buildSetGroupNotificationOidb(
    std::uint64_t sequence,
    std::uint64_t subType,
    std::uint64_t groupUin,
    GroupNotificationOperate operate,
    std::string_view message) {
    ProtoWriter body;
    body.varintField(1, static_cast<std::uint64_t>(operate));
    body.nestedField(
        2,
        [&](ProtoWriter& sub) {
            sub.varintField(1, sequence);
            sub.varintField(2, subType);
            sub.varintField(3, groupUin);
            sub.stringFieldAlways(4, message);
        },
        true);

    return encodeOidb(kCmdSetGroupNotification, kSvcSetGroupNotification, body.data());
}

std::expected<void, std::string> parseSetGroupNotificationOidb(std::span<const std::uint8_t> oidbPayload) {
    auto body = contact_fs_oidb_reply::readSuccessfulBody(oidbPayload, "OidbSvcTrpcTcp.0x10c8_1");
    if (!body.has_value()) {
        return std::unexpected(body.error());
    }
    return {};
}

}  // namespace deepsuki::qqnt::protocol
