module deepsuki.qqnt.protocol.group_operations;
import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.oidb;
import deepsuki.qqnt.protocol.proto_fields;

namespace deepsuki::qqnt::protocol {
namespace {

using codec::ProtoReader;
using codec::ProtoWriter;

namespace Wire = proto_fields::Wire;
using proto_fields::visitFields;

std::vector<std::uint8_t> build0x8FcSingleMemberOidb(
    std::uint32_t service,
    std::uint64_t groupUin,
    std::string_view targetUid,
    std::uint32_t fieldTag,
    std::string_view utf8Value) {
    ProtoWriter body;
    body.varintField(1, groupUin);
    body.nestedField(
        3,
        [&](ProtoWriter& mi) {
            mi.stringFieldAlways(1, targetUid);
            mi.bytesField(
                fieldTag,
                std::span<const std::uint8_t>(
                    reinterpret_cast<const std::uint8_t*>(utf8Value.data()),
                    utf8Value.size()));
        },
        true);
    return encodeOidb(0x8fc, service, body.data());
}

}  // namespace

std::vector<std::uint8_t> buildGroupMuteGlobalOidb(std::uint64_t groupUin, bool isMute) {
    ProtoWriter body;
    body.varintField(1, groupUin);
    body.nestedField(
        2,
        [&](ProtoWriter& info) {
            info.varintField(17, isMute ? std::numeric_limits<std::uint32_t>::max() : 0U);
        },
        true);
    return encodeOidb(0x89a, 0, body.data());
}

std::expected<void, std::string> parseGroupMuteGlobalOidb(std::span<const std::uint8_t> oidbPayload) {
    return checkVoidOidb(oidbPayload, "OidbSvcTrpcTcp.0x89a_0");
}

std::vector<std::uint8_t> buildGroupMuteMemberOidb(
    std::uint64_t groupUin,
    std::string_view targetUid,
    std::uint32_t durationSeconds) {
    ProtoWriter body;
    body.varintField(1, groupUin);
    body.varintField(2, 1);
    body.nestedField(
        3,
        [&](ProtoWriter& mute) {
            mute.stringFieldAlways(1, targetUid);
            mute.varintField(2, durationSeconds);
        },
        true);
    return encodeOidb(0x1253, 1, body.data());
}

std::expected<void, std::string> parseGroupMuteMemberOidb(std::span<const std::uint8_t> oidbPayload) {
    return checkVoidOidb(oidbPayload, "OidbSvcTrpcTcp.0x1253_1");
}

std::vector<std::uint8_t> buildGroupKickMemberOidb(
    std::uint64_t groupUin,
    std::string_view targetUid,
    bool rejectAddRequest,
    std::string_view reason) {
    ProtoWriter body;
    body.varintField(1, groupUin);
    body.stringFieldAlways(3, targetUid);
    body.boolField(4, rejectAddRequest);
    if (!reason.empty()) {
        body.stringField(5, reason);
    }
    return encodeOidb(0x8a0, 1, body.data());
}

std::expected<void, std::string> parseGroupKickMemberOidb(std::span<const std::uint8_t> oidbPayload) {
    auto oidb = decodeOidb(oidbPayload);
    if (!oidb.has_value()) {
        return std::unexpected(oidb.error());
    }
    if (oidb->result != 0) {
        std::string errMsg = oidb->message;
        visitFields(oidb->body, [&](ProtoReader& r, std::uint32_t f, std::uint32_t wt) {
            if (f == 2 && wt == Wire::LengthDelimited) {
                (void)r.readString(errMsg);
            } else {
                (void)r.skipField(wt);
            }
        });
        return std::unexpected(
            "OidbSvcTrpcTcp.0x8a0_1 failed with result " + std::to_string(oidb->result) +
            (errMsg.empty() ? "" : ": " + errMsg));
    }
    return {};
}

std::vector<std::uint8_t> buildGroupRenameOidb(std::uint64_t groupUin, std::string_view groupName) {
    ProtoWriter body;
    body.varintField(1, groupUin);
    body.nestedField(
        2,
        [&](ProtoWriter& info) {
            info.stringFieldAlways(3, groupName);
        },
        true);
    return encodeOidb(0x89a, 15, body.data());
}

std::expected<void, std::string> parseGroupRenameOidb(std::span<const std::uint8_t> oidbPayload) {
    return checkVoidOidb(oidbPayload, "OidbSvcTrpcTcp.0x89a_15");
}

std::vector<std::uint8_t> buildGroupMemberCardOidb(
    std::uint64_t groupUin,
    std::string_view targetUid,
    std::string_view card) {
    return build0x8FcSingleMemberOidb(3, groupUin, targetUid, 8, card);
}

std::expected<void, std::string> parseGroupMemberCardOidb(std::span<const std::uint8_t> oidbPayload) {
    return checkVoidOidb(oidbPayload, "OidbSvcTrpcTcp.0x8fc_3");
}

std::vector<std::uint8_t> buildGroupSpecialTitleOidb(
    std::uint64_t groupUin,
    std::string_view targetUid,
    std::string_view title) {
    return build0x8FcSingleMemberOidb(2, groupUin, targetUid, 5, title);
}

std::expected<void, std::string> parseGroupSpecialTitleOidb(std::span<const std::uint8_t> oidbPayload) {
    return checkVoidOidb(oidbPayload, "OidbSvcTrpcTcp.0x8fc_2");
}

std::vector<std::uint8_t> buildGroupQuitOidb(std::uint64_t groupUin) {
    ProtoWriter body;
    body.varintField(1, groupUin);
    return encodeOidb(0x1097, 1, body.data());
}

std::expected<void, std::string> parseGroupQuitOidb(std::span<const std::uint8_t> oidbPayload) {
    return checkVoidOidb(oidbPayload, "OidbSvcTrpcTcp.0x1097_1");
}

std::vector<std::uint8_t> buildGroupTransferOidb(
    std::uint64_t groupUin,
    std::uint64_t oldOwnerUin,
    std::uint64_t newOwnerUin) {
    ProtoWriter body;
    body.varintField(1, groupUin);
    body.varintField(2, oldOwnerUin);
    body.varintField(3, newOwnerUin);
    return encodeOidb(0x89e, 0, body.data());
}

std::expected<void, std::string> parseGroupTransferOidb(std::span<const std::uint8_t> oidbPayload) {
    return checkVoidOidb(oidbPayload, "OidbSvcTrpcTcp.0x89e_0");
}

std::vector<std::uint8_t> buildGroupRemarkOidb(std::uint64_t groupUin, std::string_view remark) {
    ProtoWriter body;
    body.nestedField(
        1,
        [&](ProtoWriter& info) {
            info.varintField(1, groupUin);
            info.bytesField(
                3,
                std::span<const std::uint8_t>(
                    reinterpret_cast<const std::uint8_t*>(remark.data()),
                    remark.size()));
        },
        true);
    return encodeOidb(0xf16, 1, body.data());
}

std::expected<void, std::string> parseGroupRemarkOidb(std::span<const std::uint8_t> oidbPayload) {
    return checkVoidOidb(oidbPayload, "OidbSvcTrpcTcp.0xf16_1");
}

std::vector<std::uint8_t> buildGroupClockInOidb(
    std::uint64_t botUin,
    std::uint64_t groupUin,
    std::string_view clientVersion) {
    ProtoWriter body;
    body.nestedField(
        2,
        [&](ProtoWriter& req) {
            req.stringField(1, std::to_string(botUin));
            req.stringField(2, std::to_string(groupUin));
            req.stringField(3, clientVersion);
        },
        true);
    return encodeOidb(0xeb7, 1, body.data());
}

std::expected<BotGroupClockInResult, std::string> parseGroupClockInOidb(
    std::span<const std::uint8_t> oidbPayload) {
    auto oidb = checkSimpleOidb(oidbPayload, "OidbSvcTrpcTcp.0xeb7_1");
    if (!oidb.has_value()) {
        return std::unexpected(oidb.error());
    }

    std::span<const std::uint8_t> writeSpan;
    visitFields(oidb->body, [&](ProtoReader& r, std::uint32_t f, std::uint32_t wt) {
        if (f == 2 && wt == Wire::LengthDelimited) {
            (void)r.readBytes(writeSpan);
        } else {
            (void)r.skipField(wt);
        }
    });
    if (writeSpan.empty()) {
        return std::unexpected("Group clock-in result was not returned");
    }

    std::int32_t retCode = 0;
    std::string retMsg;
    std::span<const std::uint8_t> doneSpan;
    visitFields(writeSpan, [&](ProtoReader& wr, std::uint32_t wf, std::uint32_t wwt) {
        if (wf == 1 && wwt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> retSpan;
            if (wr.readBytes(retSpan)) {
                visitFields(retSpan, [&](ProtoReader& rr, std::uint32_t rf, std::uint32_t rwt) {
                    if (rf == 1 && rwt == Wire::Varint) {
                        (void)rr.readI32(retCode);
                    } else if (rf == 2 && rwt == Wire::LengthDelimited) {
                        (void)rr.readString(retMsg);
                    } else {
                        (void)rr.skipField(rwt);
                    }
                });
            }
        } else if (wf == 2 && wwt == Wire::LengthDelimited) {
            (void)wr.readBytes(doneSpan);
        } else {
            (void)wr.skipField(wwt);
        }
    });
    if (retCode != 0) {
        return std::unexpected("Group clock-in failed (" + std::to_string(retCode) + "): " + retMsg);
    }

    BotGroupClockInResult result;
    result.isSuccess = true;
    std::vector<std::string> words;
    visitFields(doneSpan, [&](ProtoReader& dr, std::uint32_t df, std::uint32_t dwt) {
        if (df == 1 && dwt == Wire::LengthDelimited) {
            (void)dr.readString(result.title);
        } else if (df == 2 && dwt == Wire::LengthDelimited) {
            (void)dr.readString(result.keepDayText);
        } else if (df == 3 && dwt == Wire::LengthDelimited) {
            std::string w;
            if (dr.readString(w)) {
                words.push_back(std::move(w));
            }
        } else if (df == 4 && dwt == Wire::LengthDelimited) {
            (void)dr.readString(result.detailUrl);
        } else {
            (void)dr.skipField(dwt);
        }
    });
    if (!words.empty()) {
        result.groupRankText = words[0];
    }
    if (words.size() > 1) {
        std::int64_t ts = 0;
        const auto& s = words[1];
        auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), ts);
        if (ec == std::errc{} && ptr == s.data() + s.size()) {
            result.clockInTime = ts;
        }
    }
    return result;
}

}  // namespace deepsuki::qqnt::protocol
