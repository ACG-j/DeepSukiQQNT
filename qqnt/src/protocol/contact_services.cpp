module deepsuki.qqnt.protocol.contact_services;
import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.contact_fs_oidb_reply;
import deepsuki.qqnt.protocol.oidb;
import deepsuki.qqnt.protocol.proto_fields;
import :profile_wire;

namespace deepsuki::qqnt::protocol {
namespace {

using codec::ProtoReader;
using codec::ProtoWriter;
using proto_fields::visitFields;

namespace Wire = proto_fields::Wire;

constexpr std::uint32_t kCmdFetchFriends = 0xfd4;
constexpr std::uint32_t kSvcFetchFriends = 1;

void appendRawVarint(std::vector<std::uint8_t>& out, std::uint64_t value) {
    while (value >= 0x80) {
        out.push_back(static_cast<std::uint8_t>((value & 0x7FU) | 0x80U));
        value >>= 7;
    }
    out.push_back(static_cast<std::uint8_t>(value));
}

void writePackedU32Field(ProtoWriter& writer, std::uint32_t fieldNumber, std::span<const std::uint32_t> values) {
    if (values.empty()) {
        return;
    }
    std::vector<std::uint8_t> packed;
    packed.reserve(values.size() * 3);
    for (std::uint32_t value : values) {
        appendRawVarint(packed, value);
    }
    writer.bytesField(fieldNumber, packed);
}

void writeFriendBiz(ProtoWriter& parent, std::int32_t bizType, std::span<const std::uint32_t> keys) {
    parent.nestedField(
        10001,
        [&](ProtoWriter& biz) {
            biz.varintField(1, static_cast<std::uint64_t>(bizType));
            biz.nestedField(2, [&](ProtoWriter& busi) {
                writePackedU32Field(busi, 1, keys);
            });
        },
        true);
}

void parseIncPullSubBiz(
    std::span<const std::uint8_t> data,
    std::unordered_map<std::int32_t, std::int32_t>& numData,
    std::unordered_map<std::int32_t, std::string>& strData) {
    visitFields(data, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 1 && wt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> entry;
            if (!reader.readBytes(entry)) {
                return;
            }
            std::int32_t k = 0;
            std::int32_t v = 0;
            visitFields(entry, [&](ProtoReader& er, std::uint32_t ef, std::uint32_t ewt) {
                if (ef == 1 && ewt == Wire::Varint) {
                    (void)er.readI32(k);
                } else if (ef == 2 && ewt == Wire::Varint) {
                    (void)er.readI32(v);
                } else {
                    (void)er.skipField(ewt);
                }
            });
            numData[k] = v;
        } else if (field == 2 && wt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> entry;
            if (!reader.readBytes(entry)) {
                return;
            }
            std::int32_t k = 0;
            std::string v;
            visitFields(entry, [&](ProtoReader& er, std::uint32_t ef, std::uint32_t ewt) {
                if (ef == 1 && ewt == Wire::Varint) {
                    (void)er.readI32(k);
                } else if (ef == 2 && ewt == Wire::LengthDelimited) {
                    (void)er.readString(v);
                } else {
                    (void)er.skipField(ewt);
                }
            });
            strData[k] = std::move(v);
        } else {
            (void)reader.skipField(wt);
        }
    });
}

BotFriend parseIncPullFriend(std::span<const std::uint8_t> data) {
    BotFriend friendInfo;
    visitFields(data, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 1 && wt == Wire::LengthDelimited) {
            (void)reader.readString(friendInfo.uid);
        } else if (field == 2 && wt == Wire::Varint) {
            (void)reader.readI32(friendInfo.categoryId);
        } else if (field == 3 && wt == Wire::Varint) {
            (void)reader.readU64(friendInfo.uin);
        } else if (field == 10001 && wt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> entry;
            if (!reader.readBytes(entry)) {
                return;
            }
            std::int32_t bizType = 0;
            std::span<const std::uint8_t> subBizSpan;
            visitFields(entry, [&](ProtoReader& er, std::uint32_t ef, std::uint32_t ewt) {
                if (ef == 1 && ewt == Wire::Varint) {
                    (void)er.readI32(bizType);
                } else if (ef == 2 && ewt == Wire::LengthDelimited) {
                    (void)er.readBytes(subBizSpan);
                } else {
                    (void)er.skipField(ewt);
                }
            });
            if (bizType == 1 && !subBizSpan.empty()) {
                std::unordered_map<std::int32_t, std::int32_t> nums;
                std::unordered_map<std::int32_t, std::string> strs;
                parseIncPullSubBiz(subBizSpan, nums, strs);
                if (auto it = strs.find(20002); it != strs.end()) {
                    friendInfo.nickname = it->second;
                }
                if (auto it = strs.find(102); it != strs.end()) {
                    friendInfo.signature = it->second;
                }
                if (auto it = strs.find(103); it != strs.end()) {
                    friendInfo.remark = it->second;
                }
                if (auto it = strs.find(27394); it != strs.end()) {
                    friendInfo.qid = it->second;
                }
                if (auto it = nums.find(20009); it != nums.end()) {
                    friendInfo.gender = contact_profile_wire::decodeGender(static_cast<std::uint64_t>(it->second));
                }
                if (auto it = nums.find(20037); it != nums.end()) {
                    friendInfo.age = it->second >= 0 ? static_cast<std::uint32_t>(it->second) : 0;
                }
            }
        } else {
            (void)reader.skipField(wt);
        }
    });
    return friendInfo;
}

BotFriendCategory parseIncPullCategory(std::span<const std::uint8_t> data) {
    BotFriendCategory cat;
    visitFields(data, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 1 && wt == Wire::Varint) {
            (void)reader.readI32(cat.id);
        } else if (field == 2 && wt == Wire::LengthDelimited) {
            (void)reader.readString(cat.name);
        } else if (field == 3 && wt == Wire::Varint) {
            (void)reader.readI32(cat.memberCount);
        } else if (field == 4 && wt == Wire::Varint) {
            (void)reader.readI32(cat.sortId);
        } else {
            (void)reader.skipField(wt);
        }
    });
    return cat;
}

}  // namespace

std::vector<std::uint8_t> buildFetchFriendsOidb(
    std::uint32_t localSeq,
    std::int64_t time,
    std::span<const std::uint8_t> cookie) {
    ProtoWriter body;
    body.varintField(2, 300);
    if (time != 0) {
        body.signedVarintField(3, time);
    }
    body.varintField(4, localSeq);
    if (!cookie.empty()) {
        body.bytesField(5, cookie);
    }
    body.varintField(6, 1);
    body.varintField(7, static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max()));

    static constexpr std::array<std::uint32_t, 6> kBiz1Keys = {103, 102, 20002, 27394, 20009, 20037};
    static constexpr std::array<std::uint32_t, 3> kBiz4Keys = {100, 101, 102};
    static constexpr std::array<std::uint32_t, 5> kExtSnsKeys = {13578, 13579, 13573, 13572, 13568};
    static constexpr std::array<std::uint32_t, 1> kExtPrivateKeys = {4051};

    writeFriendBiz(body, 1, kBiz1Keys);
    writeFriendBiz(body, 4, kBiz4Keys);
    writePackedU32Field(body, 10002, kExtSnsKeys);
    writePackedU32Field(body, 10003, kExtPrivateKeys);

    return encodeOidb(kCmdFetchFriends, kSvcFetchFriends, body.data());
}

std::expected<FetchFriendsPage, std::string> parseFetchFriendsOidb(std::span<const std::uint8_t> oidbPayload) {
    auto body = contact_fs_oidb_reply::readSuccessfulBody(oidbPayload, "OidbSvcTrpcTcp.0xfd4_1");
    if (!body.has_value()) {
        return std::unexpected(body.error());
    }

    FetchFriendsPage page;
    visitFields(*body, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 1 && wt == Wire::Varint) {
            (void)reader.readU32(page.seq);
        } else if (field == 2 && wt == Wire::LengthDelimited) {
            (void)reader.readBytesVec(page.nextCookie);
        } else if (field == 3 && wt == Wire::Varint) {
            (void)reader.readBool(page.isEnd);
        } else if (field == 101 && wt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> span;
            if (reader.readBytes(span)) {
                page.friends.push_back(parseIncPullFriend(span));
            }
        } else if (field == 102 && wt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> span;
            if (reader.readBytes(span)) {
                page.categories.push_back(parseIncPullCategory(span));
            }
        } else {
            (void)reader.skipField(wt);
        }
    });
    return page;
}

}  // namespace deepsuki::qqnt::protocol
