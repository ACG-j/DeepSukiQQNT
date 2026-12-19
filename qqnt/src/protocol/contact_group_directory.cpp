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

constexpr std::uint32_t kCmdFetchGroups = 0xfe5;
constexpr std::uint32_t kSvcFetchGroups = 2;

constexpr std::uint32_t kCmdFetchGroupExtra = 0x88d;
constexpr std::uint32_t kSvcFetchGroupExtra = 0;

}  // namespace

std::vector<std::uint8_t> buildFetchGroupsOidb() {
    static constexpr std::array<std::uint32_t, 32> kConfig1Tags = {
        1,  2,  3,  4,  5,  8,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18,
        19, 20, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 5001, 5002, 5003,
    };
    static constexpr std::array<std::uint32_t, 8> kConfig2Tags = {1, 2, 3, 4, 5, 6, 7, 8};
    static constexpr std::array<std::uint32_t, 2> kConfig3Tags = {5, 6};

    ProtoWriter body;
    body.nestedField(
        1,
        [&](ProtoWriter& config) {
            config.nestedField(
                1,
                [](ProtoWriter& c1) {
                    for (std::uint32_t tag : kConfig1Tags) {
                        c1.boolField(tag, true);
                    }
                },
                true);
            config.nestedField(
                2,
                [](ProtoWriter& c2) {
                    for (std::uint32_t tag : kConfig2Tags) {
                        c2.boolField(tag, true);
                    }
                },
                true);
            config.nestedField(
                3,
                [](ProtoWriter& c3) {
                    for (std::uint32_t tag : kConfig3Tags) {
                        c3.boolField(tag, true);
                    }
                },
                true);
        },
        true);

    return encodeOidb(kCmdFetchGroups, kSvcFetchGroups, body.data());
}

std::expected<std::vector<BotGroup>, std::string> parseFetchGroupsOidb(std::span<const std::uint8_t> oidbPayload) {
    auto body = contact_fs_oidb_reply::readSuccessfulBody(oidbPayload, "OidbSvcTrpcTcp.0xfe5_2");
    if (!body.has_value()) {
        return std::unexpected(body.error());
    }

    std::vector<BotGroup> groups;
    visitFields(*body, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 2 && wt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> groupSpan;
            if (!reader.readBytes(groupSpan)) {
                return;
            }
            BotGroup group;
            visitFields(groupSpan, [&](ProtoReader& gr, std::uint32_t gf, std::uint32_t gwt) {
                if (gf == 3 && gwt == Wire::Varint) {
                    (void)gr.readU64(group.groupUin);
                } else if (gf == 4 && gwt == Wire::LengthDelimited) {
                    std::span<const std::uint8_t> infoSpan;
                    if (!gr.readBytes(infoSpan)) {
                        return;
                    }
                    visitFields(infoSpan, [&](ProtoReader& ir, std::uint32_t infField, std::uint32_t iwt) {
                        if (infField == 1 && iwt == Wire::LengthDelimited) {
                            std::span<const std::uint8_t> ownerSpan;
                            if (!ir.readBytes(ownerSpan)) {
                                return;
                            }
                            visitFields(ownerSpan, [&](ProtoReader& ordr, std::uint32_t of, std::uint32_t owt) {
                                if (of == 2 && owt == Wire::LengthDelimited) {
                                    (void)ordr.readString(group.ownerUid);
                                } else {
                                    (void)ordr.skipField(owt);
                                }
                            });
                        } else if (infField == 2 && iwt == Wire::Varint) {
                            (void)ir.readU64(group.createdTime);
                        } else if (infField == 3 && iwt == Wire::Varint) {
                            (void)ir.readU32(group.maxMemberCount);
                        } else if (infField == 4 && iwt == Wire::Varint) {
                            (void)ir.readU32(group.memberCount);
                        } else if (infField == 5 && iwt == Wire::LengthDelimited) {
                            (void)ir.readString(group.groupName);
                        } else if (infField == 18 && iwt == Wire::LengthDelimited) {
                            (void)ir.readString(group.description);
                        } else if (infField == 19 && iwt == Wire::LengthDelimited) {
                            (void)ir.readString(group.question);
                        } else if (infField == 30 && iwt == Wire::LengthDelimited) {
                            (void)ir.readString(group.announcement);
                        } else {
                            (void)ir.skipField(iwt);
                        }
                    });
                } else if (gf == 5 && gwt == Wire::LengthDelimited) {
                    std::span<const std::uint8_t> customSpan;
                    if (!gr.readBytes(customSpan)) {
                        return;
                    }
                    visitFields(customSpan, [&](ProtoReader& cr, std::uint32_t cf, std::uint32_t cwt) {
                        if (cf == 1 && cwt == Wire::Varint) {
                            (void)cr.readU64(group.lastSpeakTime);
                        } else if (cf == 3 && cwt == Wire::LengthDelimited) {
                            (void)cr.readString(group.remark);
                        } else if (cf == 5 && cwt == Wire::Varint) {
                            (void)cr.readU64(group.latestMessageSeq);
                        } else {
                            (void)cr.skipField(cwt);
                        }
                    });
                } else {
                    (void)gr.skipField(gwt);
                }
            });
            groups.push_back(std::move(group));
        } else {
            (void)reader.skipField(wt);
        }
    });
    return groups;
}

std::vector<std::uint8_t> buildFetchGroupExtraOidb(std::uint64_t groupUin, std::uint64_t random) {
    if (random == 0) {
        std::random_device rd;
        std::mt19937_64 gen(rd());
        random = gen();
    }

    ProtoWriter body;
    body.varintField(1, random);
    body.nestedField(
        2,
        [groupUin](ProtoWriter& cfg) {
            cfg.varintField(1, groupUin);
            cfg.nestedField(
                2,
                [](ProtoWriter& flags) {
                    flags.boolField(22, true);
                },
                true);
        },
        true);

    return encodeOidb(kCmdFetchGroupExtra, kSvcFetchGroupExtra, body.data());
}

std::expected<BotGroupExtra, std::string> parseFetchGroupExtraOidb(std::span<const std::uint8_t> oidbPayload) {
    auto body = contact_fs_oidb_reply::readSuccessfulBody(oidbPayload, "OidbSvcTrpcTcp.0x88d_0");
    if (!body.has_value()) {
        return std::unexpected(body.error());
    }

    BotGroupExtra extra;
    visitFields(*body, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 1 && wt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> infoSpan;
            if (!reader.readBytes(infoSpan)) {
                return;
            }
            visitFields(infoSpan, [&](ProtoReader& ir, std::uint32_t infField, std::uint32_t iwt) {
                if (infField == 1 && iwt == Wire::Varint) {
                    (void)ir.readU64(extra.groupUin);
                } else if (infField == 3 && iwt == Wire::LengthDelimited) {
                    std::span<const std::uint8_t> resSpan;
                    if (!ir.readBytes(resSpan)) {
                        return;
                    }
                    visitFields(resSpan, [&](ProtoReader& rr, std::uint32_t rf, std::uint32_t rwt) {
                        if (rf == 22 && rwt == Wire::Varint) {
                            (void)rr.readU64(extra.latestMessageSeq);
                        } else {
                            (void)rr.skipField(rwt);
                        }
                    });
                } else {
                    (void)ir.skipField(iwt);
                }
            });
        } else {
            (void)reader.skipField(wt);
        }
    });
    return extra;
}

}  // namespace deepsuki::qqnt::protocol
