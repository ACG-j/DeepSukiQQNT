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

constexpr std::uint32_t kCmdFetchGroupMembers = 0xfe7;
constexpr std::uint32_t kSvcFetchGroupMembers = 3;

GroupMemberPermission toMemberPermission(std::uint64_t raw) noexcept {
    switch (raw) {
        case 1:
            return GroupMemberPermission::Owner;
        case 2:
            return GroupMemberPermission::Admin;
        default:
            return GroupMemberPermission::Member;
    }
}

}  // namespace

std::vector<std::uint8_t> buildFetchGroupMembersOidb(std::uint64_t groupUin, std::span<const std::uint8_t> cookie) {
    static constexpr std::array<std::uint32_t, 19> kMemberBodyTags = {
        10, 11, 12, 13, 16, 17, 18, 20, 21, 100, 101, 102, 103, 104, 105, 106, 107, 200, 201,
    };

    ProtoWriter body;
    body.varintField(1, groupUin);
    body.varintField(2, 5);
    body.varintField(3, 2);
    body.nestedField(
        4,
        [](ProtoWriter& bw) {
            for (std::uint32_t tag : kMemberBodyTags) {
                bw.boolField(tag, true);
            }
        },
        true);
    if (!cookie.empty()) {
        body.bytesField(15, cookie);
    }

    return encodeOidb(kCmdFetchGroupMembers, kSvcFetchGroupMembers, body.data());
}

std::expected<FetchGroupMembersPage, std::string> parseFetchGroupMembersOidb(
    std::span<const std::uint8_t> oidbPayload) {
    auto body = contact_fs_oidb_reply::readSuccessfulBody(oidbPayload, "OidbSvcTrpcTcp.0xfe7_3");
    if (!body.has_value()) {
        return std::unexpected(body.error());
    }

    FetchGroupMembersPage page;
    visitFields(*body, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 1 && wt == Wire::Varint) {
            (void)reader.readU64(page.groupUin);
        } else if (field == 2 && wt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> mSpan;
            if (!reader.readBytes(mSpan)) {
                return;
            }
            BotGroupMember member;
            member.groupUin = page.groupUin;
            visitFields(mSpan, [&](ProtoReader& mr, std::uint32_t mf, std::uint32_t mwt) {
                if (mf == 1 && mwt == Wire::LengthDelimited) {
                    std::span<const std::uint8_t> idSpan;
                    if (!mr.readBytes(idSpan)) {
                        return;
                    }
                    visitFields(idSpan, [&](ProtoReader& ir, std::uint32_t idf, std::uint32_t iwt) {
                        if (idf == 2 && iwt == Wire::LengthDelimited) {
                            (void)ir.readString(member.uid);
                        } else if (idf == 4 && iwt == Wire::Varint) {
                            (void)ir.readU64(member.uin);
                        } else {
                            (void)ir.skipField(iwt);
                        }
                    });
                } else if (mf == 10 && mwt == Wire::LengthDelimited) {
                    (void)mr.readString(member.nickname);
                } else if (mf == 11 && mwt == Wire::LengthDelimited) {
                    std::span<const std::uint8_t> cardSpan;
                    if (!mr.readBytes(cardSpan)) {
                        return;
                    }
                    visitFields(cardSpan, [&](ProtoReader& cr, std::uint32_t cf, std::uint32_t cwt) {
                        if (cf == 2 && cwt == Wire::LengthDelimited) {
                            (void)cr.readString(member.card);
                        } else {
                            (void)cr.skipField(cwt);
                        }
                    });
                } else if (mf == 12 && mwt == Wire::LengthDelimited) {
                    std::span<const std::uint8_t> lvlSpan;
                    if (!mr.readBytes(lvlSpan)) {
                        return;
                    }
                    visitFields(lvlSpan, [&](ProtoReader& lr, std::uint32_t lf, std::uint32_t lwt) {
                        if (lf == 2 && lwt == Wire::Varint) {
                            (void)lr.readU32(member.level);
                        } else {
                            (void)lr.skipField(lwt);
                        }
                    });
                } else if (mf == 17 && mwt == Wire::LengthDelimited) {
                    (void)mr.readString(member.specialTitle);
                } else if (mf == 100 && mwt == Wire::Varint) {
                    (void)mr.readU64(member.joinTime);
                } else if (mf == 101 && mwt == Wire::Varint) {
                    (void)mr.readU64(member.lastMsgTime);
                } else if (mf == 102 && mwt == Wire::Varint) {
                    (void)mr.readU64(member.shutUpTimestamp);
                } else if (mf == 107 && mwt == Wire::Varint) {
                    std::uint64_t perm = 0;
                    if (mr.readVarint(perm)) {
                        member.permission = toMemberPermission(perm);
                    }
                } else {
                    (void)mr.skipField(mwt);
                }
            });
            page.members.push_back(std::move(member));
        } else if (field == 3 && wt == Wire::Varint) {
            (void)reader.readU32(page.memberCount);
        } else if (field == 15 && wt == Wire::LengthDelimited) {
            (void)reader.readBytesVec(page.nextCookie);
        } else {
            (void)reader.skipField(wt);
        }
    });

    for (auto& m : page.members) {
        if (m.groupUin == 0) {
            m.groupUin = page.groupUin;
        }
    }
    return page;
}

}  // namespace deepsuki::qqnt::protocol
