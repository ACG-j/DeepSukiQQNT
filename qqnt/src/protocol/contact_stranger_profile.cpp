#include "deepsuki/qqnt/protocol/contact_services.hpp"

#include <array>
#include <unordered_map>
#include <utility>
#include "contact_profile_wire.hpp"
#include "contact_fs_oidb_reply.hpp"

import deepsuki.qqnt.protocol.oidb;

namespace deepsuki::qqnt::protocol {
namespace {

using codec::ProtoReader;
using codec::ProtoWriter;
using proto_fields::visitFields;

namespace Wire = proto_fields::Wire;

constexpr uint32_t kCmdFetchStranger = 0xfe1;
constexpr uint32_t kSvcFetchStranger = 2;

std::string bytesToUtf8(std::span<const uint8_t> bytes) {
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

void writeStrangerKeys(ProtoWriter& req) {
    static constexpr std::array<uint64_t, 19> kStrangerKeys = {
        101, 102, 103, 104, 105, 107,
        20002, 20003, 20004, 20006, 20009, 20011, 20016, 20020, 20021, 20026, 20031, 20037, 27394,
    };
    for (uint64_t key : kStrangerKeys) {
        req.nestedField(
            3,
            [key](ProtoWriter& kw) {
                kw.varintField(1, key);
            },
            true);
    }
}

}  // namespace

std::vector<uint8_t> buildFetchStrangerByUinOidb(uint64_t uin) {
    ProtoWriter body;
    body.varintField(1, uin);
    writeStrangerKeys(body);
    return encodeOidb(kCmdFetchStranger, kSvcFetchStranger, body.data(), 1);
}

std::vector<uint8_t> buildFetchStrangerByUidOidb(std::string_view uid) {
    ProtoWriter body;
    body.stringField(1, uid);
    writeStrangerKeys(body);
    return encodeOidb(kCmdFetchStranger, kSvcFetchStranger, body.data(), 0);
}

std::expected<BotStranger, std::string> parseFetchStrangerOidb(std::span<const uint8_t> oidbPayload) {
    auto body = contact_fs_oidb_reply::readSuccessfulBody(oidbPayload, "OidbSvcTrpcTcp.0xfe1_2");
    if (!body.has_value()) {
        return std::unexpected(body.error());
    }

    BotStranger stranger;
    std::unordered_map<uint64_t, uint64_t> nums;
    std::unordered_map<uint64_t, std::vector<uint8_t>> bytes;

    visitFields(*body, [&](ProtoReader& reader, uint32_t field, uint32_t wt) {
        if (field == 1 && wt == Wire::LengthDelimited) {
            std::span<const uint8_t> bodySpan;
            if (!reader.readBytes(bodySpan)) {
                return;
            }
            visitFields(bodySpan, [&](ProtoReader& br, uint32_t bf, uint32_t bwt) {
                if (bf == 2 && bwt == Wire::LengthDelimited) {
                    std::span<const uint8_t> propsSpan;
                    if (!br.readBytes(propsSpan)) {
                        return;
                    }
                    visitFields(propsSpan, [&](ProtoReader& pr, uint32_t pf, uint32_t pwt) {
                        if (pf == 1 && pwt == Wire::LengthDelimited) {
                            std::span<const uint8_t> entry;
                            if (!pr.readBytes(entry)) {
                                return;
                            }
                            uint64_t k = 0;
                            uint64_t v = 0;
                            visitFields(entry, [&](ProtoReader& er, uint32_t ef, uint32_t ewt) {
                                if (ef == 1 && ewt == Wire::Varint) {
                                    (void)er.readVarint(k);
                                } else if (ef == 2 && ewt == Wire::Varint) {
                                    (void)er.readVarint(v);
                                } else {
                                    (void)er.skipField(ewt);
                                }
                            });
                            nums[k] = v;
                        } else if (pf == 2 && pwt == Wire::LengthDelimited) {
                            std::span<const uint8_t> entry;
                            if (!pr.readBytes(entry)) {
                                return;
                            }
                            uint64_t k = 0;
                            std::vector<uint8_t> v;
                            visitFields(entry, [&](ProtoReader& er, uint32_t ef, uint32_t ewt) {
                                if (ef == 1 && ewt == Wire::Varint) {
                                    (void)er.readVarint(k);
                                } else if (ef == 2 && ewt == Wire::LengthDelimited) {
                                    (void)er.readBytesVec(v);
                                } else {
                                    (void)er.skipField(ewt);
                                }
                            });
                            bytes[k] = std::move(v);
                        } else {
                            (void)pr.skipField(pwt);
                        }
                    });
                } else if (bf == 3 && bwt == Wire::Varint) {
                    (void)br.readU64(stranger.uin);
                } else {
                    (void)br.skipField(bwt);
                }
            });
        } else {
            (void)reader.skipField(wt);
        }
    });

    auto nickIt = bytes.find(20002);
    if (nickIt == bytes.end()) {
        return std::unexpected("Stranger nickname missing in 0xfe1_2 response");
    }
    stranger.nickname = bytesToUtf8(nickIt->second);
    if (auto it = bytes.find(102); it != bytes.end()) {
        stranger.signature = bytesToUtf8(it->second);
    }
    if (auto it = bytes.find(103); it != bytes.end()) {
        stranger.remark = bytesToUtf8(it->second);
    }
    if (auto it = bytes.find(27394); it != bytes.end()) {
        stranger.qid = bytesToUtf8(it->second);
    }
    if (auto it = bytes.find(20003); it != bytes.end()) {
        stranger.country = bytesToUtf8(it->second);
    }
    if (auto it = bytes.find(20020); it != bytes.end()) {
        stranger.province = bytesToUtf8(it->second);
    }
    if (auto it = bytes.find(20004); it != bytes.end()) {
        stranger.city = bytesToUtf8(it->second);
    }
    if (auto it = nums.find(105); it != nums.end()) {
        stranger.level = static_cast<uint32_t>(it->second);
    }
    if (auto it = nums.find(20009); it != nums.end()) {
        stranger.gender = contact_profile_wire::decodeGender(it->second);
    }
    if (auto it = nums.find(20037); it != nums.end()) {
        stranger.age = static_cast<uint32_t>(it->second);
    }
    return stranger;
}

}  // namespace deepsuki::qqnt::protocol
