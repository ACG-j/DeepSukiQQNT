module deepsuki.qqnt.protocol.message_codec;
import std;
import :group_notice;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.proto_fields;

namespace deepsuki::qqnt::protocol::message_detail {

namespace {

using codec::ProtoReader;
using proto_fields::ProtoWireType;
using proto_fields::visitFields;
namespace Wire = proto_fields::Wire;

std::uint32_t readBigEndianU32(std::span<const std::uint8_t> data, std::size_t offset) noexcept {
    return (static_cast<std::uint32_t>(data[offset]) << 24) |
           (static_cast<std::uint32_t>(data[offset + 1]) << 16) |
           (static_cast<std::uint32_t>(data[offset + 2]) << 8) |
           static_cast<std::uint32_t>(data[offset + 3]);
}

std::uint16_t readBigEndianU16(std::span<const std::uint8_t> data, std::size_t offset) noexcept {
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(data[offset]) << 8) | data[offset + 1]);
}

}  // namespace

std::expected<PushEvent, std::string> parse0x2DCNotice(
    std::uint32_t contentSubType,
    std::uint64_t selfUin,
    std::span<const std::uint8_t> msgContent) {
    if (contentSubType == 12) {
        // Verified against acidify GroupMute.kt (raw protobuf, no 7-byte header)
        GroupMuteNotice mute;
        std::span<const std::uint8_t> infoSpan;
        visitFields(msgContent, [&](ProtoReader& r, std::uint32_t f, ProtoWireType wt) {
            if (f == 1 && wt == Wire::Varint) {
                (void)r.readU64(mute.groupUin);
            } else if (f == 4 && wt == Wire::LengthDelimited) {
                (void)r.readString(mute.operatorUid);
            } else if (f == 5 && wt == Wire::LengthDelimited) {
                (void)r.readBytes(infoSpan);
            } else {
                (void)r.skipField(wt);
            }
        });
        if (infoSpan.empty()) {
            return std::unexpected("0x2DC_12 GroupMute missing Info");
        }
        std::span<const std::uint8_t> stateSpan;
        visitFields(infoSpan, [&](ProtoReader& ir, std::uint32_t inf, ProtoWireType iwt) {
            if (inf == 3 && iwt == Wire::LengthDelimited) {
                (void)ir.readBytes(stateSpan);
            } else {
                (void)ir.skipField(iwt);
            }
        });
        if (stateSpan.empty()) {
            return std::unexpected("0x2DC_12 GroupMute missing State");
        }
        visitFields(stateSpan, [&](ProtoReader& sr, std::uint32_t sf, ProtoWireType swt) {
            if (sf == 1 && swt == Wire::LengthDelimited) {
                (void)sr.readString(mute.targetUid);
            } else if (sf == 2 && swt == Wire::Varint) {
                (void)sr.readU32(mute.duration);
            } else {
                (void)sr.skipField(swt);
            }
        });
        return mute;
    }

    if (msgContent.size() < 7) {
        return std::unexpected("0x2DC MsgContent shorter than 7-byte header");
    }
    const std::uint64_t prefixGroupUin = readBigEndianU32(msgContent, 0);
    const std::uint16_t protoLen = readBigEndianU16(msgContent, 5);
    if (7U + protoLen > msgContent.size()) {
        return std::unexpected("0x2DC NotifyMessageBody exceeds MsgContent bounds");
    }
    const auto protoSpan = msgContent.subspan(7, protoLen);

    std::uint32_t notifyType = 0;
    std::uint32_t innerSubType = 0;
    std::uint64_t bodyGroupUin = 0;
    std::string bodyOperatorUid;
    std::span<const std::uint8_t> recallSpan;
    std::span<const std::uint8_t> grayTipSpan;
    std::span<const std::uint8_t> reactionSpan;

    visitFields(protoSpan, [&](ProtoReader& reader, std::uint32_t field, ProtoWireType wt) {
        if (field == 1 && wt == Wire::Varint) {
            (void)reader.readU32(notifyType);
        } else if (field == 4 && wt == Wire::Varint) {
            (void)reader.readU64(bodyGroupUin);
        } else if (field == 11 && wt == Wire::LengthDelimited) {
            (void)reader.readBytes(recallSpan);
        } else if (field == 13 && wt == Wire::Varint) {
            (void)reader.readU32(innerSubType);
        } else if (field == 21 && wt == Wire::LengthDelimited) {
            (void)reader.readString(bodyOperatorUid);
        } else if (field == 26 && wt == Wire::LengthDelimited) {
            (void)reader.readBytes(grayTipSpan);
        } else if (field == 44 && wt == Wire::LengthDelimited) {
            (void)reader.readBytes(reactionSpan);
        } else {
            (void)reader.skipField(wt);
        }
    });

    const std::uint64_t groupUin = (bodyGroupUin != 0) ? bodyGroupUin : prefixGroupUin;

    if (contentSubType == 17 && !recallSpan.empty()) {
        GroupRecallNotice notice;
        notice.groupUin = groupUin;
        visitFields(recallSpan, [&](ProtoReader& rr, std::uint32_t rf, ProtoWireType rwt) {
            if (rf == 1 && rwt == Wire::LengthDelimited) {
                (void)rr.readString(notice.operatorUid);
            } else if (rf == 3 && rwt == Wire::LengthDelimited && notice.sequence == 0) {
                std::span<const std::uint8_t> msgSpan;
                if (rr.readBytes(msgSpan)) {
                    visitFields(msgSpan, [&](ProtoReader& mr, std::uint32_t mf, ProtoWireType mwt) {
                        if (mf == 1 && mwt == Wire::Varint) {
                            (void)mr.readU64(notice.sequence);
                        } else if (mf == 2 && mwt == Wire::Varint) {
                            (void)mr.readU64(notice.timestamp);
                        } else if (mf == 3 && mwt == Wire::Varint) {
                            (void)mr.readU32(notice.random);
                        } else if (mf == 6 && mwt == Wire::LengthDelimited) {
                            (void)mr.readString(notice.authorUid);
                        } else {
                            (void)mr.skipField(mwt);
                        }
                    });
                }
            } else if (rf == 9 && rwt == Wire::LengthDelimited) {
                std::span<const std::uint8_t> tipSpan;
                if (rr.readBytes(tipSpan)) {
                    visitFields(tipSpan, [&](ProtoReader& tr, std::uint32_t tf, ProtoWireType twt) {
                        if (tf == 2 && twt == Wire::LengthDelimited) {
                            (void)tr.readString(notice.tip);
                        } else {
                            (void)tr.skipField(twt);
                        }
                    });
                }
            } else {
                (void)rr.skipField(rwt);
            }
        });
        if (notice.operatorUid.empty()) {
            notice.operatorUid = bodyOperatorUid;
        }
        return notice;
    }

    if (contentSubType == 20 && innerSubType == 19 && !grayTipSpan.empty()) {
        std::uint64_t busiType = 0;
        std::unordered_map<std::string, std::string> params;
        visitFields(grayTipSpan, [&](ProtoReader& gr, std::uint32_t gf, ProtoWireType gwt) {
            if (gf == 1 && gwt == Wire::Varint) {
                (void)gr.readU64(busiType);
            } else if (gf == 7 && gwt == Wire::LengthDelimited) {
                std::span<const std::uint8_t> tpSpan;
                if (gr.readBytes(tpSpan)) {
                    std::string k;
                    std::string v;
                    visitFields(tpSpan, [&](ProtoReader& tr, std::uint32_t tf, ProtoWireType twt) {
                        if (tf == 1 && twt == Wire::LengthDelimited) {
                            (void)tr.readString(k);
                        } else if (tf == 2 && twt == Wire::LengthDelimited) {
                            (void)tr.readString(v);
                        } else {
                            (void)tr.skipField(twt);
                        }
                    });
                    if (!k.empty()) {
                        params[std::move(k)] = std::move(v);
                    }
                }
            } else {
                (void)gr.skipField(gwt);
            }
        });
        if (busiType == 12) {
            GroupNudgeNotice nudge;
            nudge.groupUin = prefixGroupUin != 0 ? prefixGroupUin : groupUin;
            if (auto it = params.find("uin_str1"); it != params.end()) {
                nudge.operatorUin = std::strtoull(it->second.c_str(), nullptr, 10);
            }
            if (auto it = params.find("uin_str2"); it != params.end()) {
                nudge.targetUin = std::strtoull(it->second.c_str(), nullptr, 10);
            }
            if (auto it = params.find("action_str"); it != params.end()) {
                nudge.action = it->second;
            } else if (auto alt = params.find("alt_str1"); alt != params.end()) {
                nudge.action = alt->second;
            }
            if (auto it = params.find("suffix_str"); it != params.end()) {
                nudge.suffix = it->second;
            }
            return nudge;
        }
    }

    if (contentSubType == 16 && innerSubType == 35 && !reactionSpan.empty()) {
        GroupReactionNotice react;
        react.groupUin = groupUin;
        std::span<const std::uint8_t> data1Span;
        visitFields(reactionSpan, [&](ProtoReader& r0, std::uint32_t f0, ProtoWireType wt0) {
            if (f0 == 1 && wt0 == Wire::LengthDelimited) {
                (void)r0.readBytes(data1Span);
            } else {
                (void)r0.skipField(wt0);
            }
        });
        std::span<const std::uint8_t> data2Span;
        visitFields(data1Span, [&](ProtoReader& r1, std::uint32_t f1, ProtoWireType wt1) {
            if (f1 == 1 && wt1 == Wire::LengthDelimited) {
                (void)r1.readBytes(data2Span);
            } else {
                (void)r1.skipField(wt1);
            }
        });
        visitFields(data2Span, [&](ProtoReader& r2, std::uint32_t f2, ProtoWireType wt2) {
            if (f2 == 2 && wt2 == Wire::LengthDelimited) {
                std::span<const std::uint8_t> tgtSpan;
                if (r2.readBytes(tgtSpan)) {
                    visitFields(tgtSpan, [&](ProtoReader& tr, std::uint32_t tf, ProtoWireType twt) {
                        if (tf == 1 && twt == Wire::Varint) {
                            (void)tr.readU64(react.sequence);
                        } else {
                            (void)tr.skipField(twt);
                        }
                    });
                }
            } else if (f2 == 3 && wt2 == Wire::LengthDelimited) {
                std::span<const std::uint8_t> d3Span;
                if (r2.readBytes(d3Span)) {
                    std::uint32_t opType = 1;
                    visitFields(d3Span, [&](ProtoReader& d3r, std::uint32_t d3f, ProtoWireType d3wt) {
                        if (d3f == 1 && d3wt == Wire::LengthDelimited) {
                            (void)d3r.readString(react.code);
                        } else if (d3f == 3 && d3wt == Wire::Varint) {
                            (void)d3r.readU32(react.count);
                        } else if (d3f == 4 && d3wt == Wire::LengthDelimited) {
                            (void)d3r.readString(react.operatorUid);
                        } else if (d3f == 5 && d3wt == Wire::Varint) {
                            (void)d3r.readU32(opType);
                        } else {
                            (void)d3r.skipField(d3wt);
                        }
                    });
                    react.isAdd = (opType == 1);
                }
            } else {
                (void)r2.skipField(wt2);
            }
        });
        return react;
    }

    (void)selfUin;
    return std::unexpected("Unsupported 0x2DC notice subtype " + std::to_string(contentSubType));
}

}  // namespace deepsuki::qqnt::protocol::message_detail
