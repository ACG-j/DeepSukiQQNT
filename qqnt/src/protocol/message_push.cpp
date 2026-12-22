module deepsuki.qqnt.protocol.message_codec;
import std;
import :byte_strings;
import :common_message;
import :group_notice;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.account_ext;
import deepsuki.qqnt.protocol.proto_fields;

namespace deepsuki::qqnt::protocol {

namespace {

using codec::ProtoReader;
using codec::ProtoWriter;
using proto_fields::ProtoWireType;
using proto_fields::visitFields;
namespace Wire = proto_fields::Wire;
using message_detail::bytesToUtf8;
using message_detail::parse0x2DCNotice;
using message_detail::parseCommonMessageInternal;

}  // namespace

std::vector<std::uint8_t> buildSsoPushAckRequest(std::span<const std::uint8_t> pushToken) {
    ProtoWriter writer;
    writer.bytesField(1, pushToken);
    return writer.take();
}

std::expected<PushEvent, std::string> parseMsgPush(
    std::span<const std::uint8_t> msgPushPayload,
    std::uint64_t selfUin) {
    return parseMsgPushPacket(msgPushPayload, selfUin).event;
}

ParsedMsgPushPacket parseMsgPushPacket(
    std::span<const std::uint8_t> msgPushPayload,
    std::uint64_t selfUin) {
    ParsedMsgPushPacket result;
    if (msgPushPayload.empty()) {
        result.event = std::unexpected("Empty MsgPush payload");
        return result;
    }

    std::span<const std::uint8_t> commonMsgSpan;
    visitFields(msgPushPayload, [&](ProtoReader& reader, std::uint32_t field, ProtoWireType wt) {
        if (field == 1 && wt == Wire::LengthDelimited) {
            (void)reader.readBytes(commonMsgSpan);
        } else if (field == 3 && wt == Wire::Varint) {
            (void)reader.readU32(result.pushFlag);
        } else if (field == 4 && wt == Wire::LengthDelimited) {
            (void)reader.readBytesVec(result.pushToken);
        } else {
            (void)reader.skipField(wt);
        }
    });

    if (commonMsgSpan.empty()) {
        result.event = std::unexpected("MsgPush missing CommonMessage field 1");
        return result;
    }

    std::uint32_t contentType = 0;
    std::uint32_t contentSubType = 0;
    std::uint64_t fromUin = 0;
    std::string fromUid;
    std::span<const std::uint8_t> msgContent;

    visitFields(commonMsgSpan, [&](ProtoReader& reader, std::uint32_t field, ProtoWireType wt) {
        if (field == 1 && wt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> rhSpan;
            if (!reader.readBytes(rhSpan)) {
                return;
            }
            visitFields(rhSpan, [&](ProtoReader& rhr, std::uint32_t rf, ProtoWireType rwt) {
                if (rf == 1 && rwt == Wire::Varint) {
                    (void)rhr.readU64(fromUin);
                } else if (rf == 2 && rwt == Wire::LengthDelimited) {
                    (void)rhr.readString(fromUid);
                } else {
                    (void)rhr.skipField(rwt);
                }
            });
        } else if (field == 2 && wt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> chSpan;
            if (!reader.readBytes(chSpan)) {
                return;
            }
            visitFields(chSpan, [&](ProtoReader& chr, std::uint32_t cf, ProtoWireType cwt) {
                if (cf == 1 && cwt == Wire::Varint) {
                    (void)chr.readU32(contentType);
                } else if (cf == 2 && cwt == Wire::Varint) {
                    (void)chr.readU32(contentSubType);
                } else {
                    (void)chr.skipField(cwt);
                }
            });
        } else if (field == 3 && wt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> bodySpan;
            if (!reader.readBytes(bodySpan)) {
                return;
            }
            visitFields(bodySpan, [&](ProtoReader& br, std::uint32_t bf, ProtoWireType bwt) {
                if (bf == 2 && bwt == Wire::LengthDelimited) {
                    (void)br.readBytes(msgContent);
                } else {
                    (void)br.skipField(bwt);
                }
            });
        } else {
            (void)reader.skipField(wt);
        }
    });

    result.event = [&]() -> std::expected<PushEvent, std::string> {
        if (contentType == 82 || contentType == 166 || contentType == 141) {
            return parseCommonMessageInternal(commonMsgSpan, selfUin);
        }

        if (contentType == 529) {
            if (contentSubType == 7) {
                return std::unexpected("Unsupported 0x211 subtype 7 (dataline)");
            }
            auto msg = parseCommonMessageInternal(commonMsgSpan, selfUin);
            if (msg.segments.empty()) {
                return std::unexpected("Ignored offline file receipt or empty 0x211 push");
            }
            return msg;
        }

        if (contentType == 732) {
            return parse0x2DCNotice(contentSubType, selfUin, msgContent);
        }

        if (contentType == 33 || contentType == 34) {
            GroupMemberChangeNotice notice;
            notice.isIncrease = (contentType == 33);
            std::vector<std::uint8_t> opBytes;
            visitFields(msgContent, [&](ProtoReader& r, std::uint32_t f, ProtoWireType wt) {
                if (f == 1 && wt == Wire::Varint) {
                    (void)r.readU64(notice.groupUin);
                } else if (f == 3 && wt == Wire::LengthDelimited) {
                    (void)r.readString(notice.memberUid);
                } else if (f == 4 && wt == Wire::Varint) {
                    (void)r.readU32(notice.subType);
                } else if (f == 5 && wt == Wire::LengthDelimited) {
                    (void)r.readBytesVec(opBytes);
                } else {
                    (void)r.skipField(wt);
                }
            });
            if (!opBytes.empty()) {
                if (notice.isIncrease) {
                    notice.operatorUid = bytesToUtf8(opBytes);
                } else if (notice.subType != 130) {
                    visitFields(opBytes, [&](ProtoReader& ordr, std::uint32_t of, ProtoWireType owt) {
                        if (of == 1 && owt == Wire::LengthDelimited) {
                            std::span<const std::uint8_t> innerOp;
                            if (ordr.readBytes(innerOp)) {
                                visitFields(innerOp, [&](ProtoReader& ir, std::uint32_t inf, ProtoWireType iwt) {
                                    if (inf == 1 && iwt == Wire::LengthDelimited) {
                                        (void)ir.readString(notice.operatorUid);
                                    } else {
                                        (void)ir.skipField(iwt);
                                    }
                                });
                            }
                        } else {
                            (void)ordr.skipField(owt);
                        }
                    });
                }
            }
            return notice;
        }

        if (contentType == 84) {
            GroupJoinRequestNotice joinReq;
            visitFields(msgContent, [&](ProtoReader& r, std::uint32_t f, ProtoWireType wt) {
                if (f == 1 && wt == Wire::Varint) {
                    (void)r.readU64(joinReq.groupUin);
                } else if (f == 3 && wt == Wire::LengthDelimited) {
                    (void)r.readString(joinReq.targetUid);
                } else if (f == 5 && wt == Wire::LengthDelimited) {
                    (void)r.readString(joinReq.comment);
                } else {
                    (void)r.skipField(wt);
                }
            });
            return joinReq;
        }

        if (contentType == 525) {
            std::uint64_t evSubType = 0;
            std::span<const std::uint8_t> body;
            visitFields(msgContent, [&](ProtoReader& r, std::uint32_t f, ProtoWireType wt) {
                if (f == 1 && wt == Wire::Varint) {
                    (void)r.readVarint(evSubType);
                } else if (f == 2 && wt == Wire::LengthDelimited) {
                    (void)r.readBytes(body);
                } else {
                    (void)r.skipField(wt);
                }
            });
            if (evSubType == 87 && !body.empty()) {
                GroupInviteNotice invite;
                visitFields(body, [&](ProtoReader& r, std::uint32_t f, ProtoWireType wt) {
                    if (f == 1 && wt == Wire::LengthDelimited) {
                        std::span<const std::uint8_t> inner;
                        if (r.readBytes(inner)) {
                            visitFields(inner, [&](ProtoReader& ir, std::uint32_t inf, ProtoWireType iwt) {
                                if (inf == 1 && iwt == Wire::Varint) {
                                    (void)ir.readU64(invite.groupUin);
                                } else if (inf == 5 && iwt == Wire::LengthDelimited) {
                                    (void)ir.readString(invite.targetUid);
                                } else if (inf == 6 && iwt == Wire::LengthDelimited) {
                                    (void)ir.readString(invite.invitorUid);
                                } else {
                                    (void)ir.skipField(iwt);
                                }
                            });
                        }
                    } else {
                        (void)r.skipField(wt);
                    }
                });
                return invite;
            }
            return std::unexpected("Unsupported 0x20D subtype " + std::to_string(evSubType));
        }

        if (contentType == 528) {
            if (contentSubType == 35) {
                FriendRequestNotice req;
                req.sourceUin = fromUin;
                req.sourceUid = fromUid;
                visitFields(msgContent, [&](ProtoReader& r, std::uint32_t f, ProtoWireType wt) {
                    if (f == 1 && wt == Wire::LengthDelimited) {
                        std::span<const std::uint8_t> info;
                        if (r.readBytes(info)) {
                            visitFields(info, [&](ProtoReader& ir, std::uint32_t inf, ProtoWireType iwt) {
                                if (inf == 2 && iwt == Wire::LengthDelimited) {
                                    (void)ir.readString(req.sourceUid);
                                } else if (inf == 10 && iwt == Wire::LengthDelimited) {
                                    (void)ir.readString(req.message);
                                } else if (inf == 11 && iwt == Wire::LengthDelimited) {
                                    (void)ir.readString(req.source);
                                } else {
                                    (void)ir.skipField(iwt);
                                }
                            });
                        }
                    } else {
                        (void)r.skipField(wt);
                    }
                });
                return req;
            }
            if (contentSubType == 138 || contentSubType == 139) {
                FriendRecallNotice recall;
                visitFields(msgContent, [&](ProtoReader& r, std::uint32_t f, ProtoWireType wt) {
                    if (f == 1 && wt == Wire::LengthDelimited) {
                        std::span<const std::uint8_t> info;
                        if (r.readBytes(info)) {
                            visitFields(info, [&](ProtoReader& ir, std::uint32_t inf, ProtoWireType iwt) {
                                if (inf == 1 && iwt == Wire::LengthDelimited) {
                                    (void)ir.readString(recall.fromUid);
                                } else if (inf == 2 && iwt == Wire::LengthDelimited) {
                                    (void)ir.readString(recall.toUid);
                                } else if (inf == 13 && iwt == Wire::LengthDelimited) {
                                    std::span<const std::uint8_t> tipSpan;
                                    if (ir.readBytes(tipSpan)) {
                                        visitFields(tipSpan, [&](ProtoReader& tr, std::uint32_t tf, ProtoWireType twt) {
                                            if (tf == 2 && twt == Wire::LengthDelimited) {
                                                (void)tr.readString(recall.tip);
                                            } else {
                                                (void)tr.skipField(twt);
                                            }
                                        });
                                    }
                                } else if (inf == 20 && iwt == Wire::Varint) {
                                    (void)ir.readU64(recall.sequence);
                                } else {
                                    (void)ir.skipField(iwt);
                                }
                            });
                        }
                    } else {
                        (void)r.skipField(wt);
                    }
                });
                return recall;
            }
            if (contentSubType == 61) {
                const auto ptt = parsePttTransPush(msgContent);
                return PttTransNotice{.msgId = ptt.msgId, .text = ptt.text};
            }
            return std::unexpected("Unsupported 0x210 subtype " + std::to_string(contentSubType));
        }

        return std::unexpected("Unsupported MsgPush ContentHead.Type " + std::to_string(contentType));
    }();
    return result;
}

}  // namespace deepsuki::qqnt::protocol
