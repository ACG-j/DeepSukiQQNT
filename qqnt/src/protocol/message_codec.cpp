module deepsuki.qqnt.protocol.message_codec;
import std;
import :byte_strings;
import :common_message;
import :element_decode;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.proto_fields;

namespace deepsuki::qqnt::protocol {

namespace {

using codec::ProtoReader;
using proto_fields::ProtoWireType;
using proto_fields::visitFields;
namespace Wire = proto_fields::Wire;
using message_detail::bytesToHexLower;
using message_detail::bytesToUtf8;
using message_detail::parseCommonMessageInternal;
using message_detail::parseSingleElem;

void mergeImageSegment(MessageSegment& dst, const MessageSegment& ntv2) {
    if (!ntv2.fileId.empty()) {
        dst.fileId = ntv2.fileId;
        dst.ntv2IndexNode = ntv2.ntv2IndexNode;
    }
    if (!ntv2.fileName.empty()) {
        dst.fileName = ntv2.fileName;
    }
    if (!ntv2.fileMd5.empty()) {
        dst.fileMd5 = ntv2.fileMd5;
    }
    if (!ntv2.fileSha1.empty()) {
        dst.fileSha1 = ntv2.fileSha1;
    }
    if (!ntv2.url.empty()) {
        dst.url = ntv2.url;
    }
    if (ntv2.fileSize != 0) {
        dst.fileSize = ntv2.fileSize;
    }
    if (ntv2.width != 0) {
        dst.width = ntv2.width;
    }
    if (ntv2.height != 0) {
        dst.height = ntv2.height;
    }
    if (ntv2.subType != 0) {
        dst.subType = ntv2.subType;
    }
    if (ntv2.storeId != 0) {
        dst.storeId = ntv2.storeId;
    }
    if (!ntv2.summary.empty() && !(dst.isFlash && ntv2.summary == "[图片]")) {
        dst.summary = ntv2.summary;
    }
    if (ntv2.isFlash) {
        dst.isFlash = true;
    }
    dst.busiType = ntv2.busiType;
}

std::optional<MessageSegment> parseNotOnlineFile(std::span<const std::uint8_t> fileSpan) {
    MessageSegment seg;
    seg.kind = SegmentKind::File;
    std::uint32_t fileType = 0;
    std::uint32_t subcmd = 0;
    std::uint32_t downloadFlag = 0;
    std::vector<std::uint8_t> md5Bytes;
    visitFields(fileSpan, [&](ProtoReader& fr, std::uint32_t ff, ProtoWireType fwt) {
        if (ff == 1 && fwt == Wire::Varint) {
            (void)fr.readU32(fileType);
        } else if (ff == 3 && fwt == Wire::LengthDelimited) {
            (void)fr.readString(seg.fileId);
        } else if (ff == 4 && fwt == Wire::LengthDelimited) {
            (void)fr.readBytesVec(md5Bytes);
        } else if (ff == 5 && fwt == Wire::LengthDelimited) {
            (void)fr.readString(seg.fileName);
        } else if (ff == 6 && fwt == Wire::Varint) {
            (void)fr.readU64(seg.fileSize);
        } else if (ff == 9 && fwt == Wire::Varint) {
            (void)fr.readU32(subcmd);
        } else if (ff == 12 && fwt == Wire::Varint) {
            (void)fr.readU32(downloadFlag);
        } else if (ff == 57 && fwt == Wire::LengthDelimited) {
            (void)fr.readString(seg.fileHash);
        } else {
            (void)fr.skipField(fwt);
        }
    });
    if (downloadFlag == 2 || (fileType == 1 && subcmd == 2) || seg.fileId.empty()) {
        return std::nullopt;
    }
    seg.fileMd5 = bytesToHexLower(md5Bytes);
    return seg;
}

}  // namespace

BotMessage message_detail::parseCommonMessageInternal(std::span<const std::uint8_t> data, std::uint64_t selfUin) {
    BotMessage msg;
    std::span<const std::uint8_t> bodySpan;

    visitFields(data, [&](ProtoReader& reader, std::uint32_t field, ProtoWireType wt) {
        if (field == 1 && wt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> rhSpan;
            if (!reader.readBytes(rhSpan)) {
                return;
            }
            visitFields(rhSpan, [&](ProtoReader& rhr, std::uint32_t rf, ProtoWireType rwt) {
                if (rf == 1 && rwt == Wire::Varint) {
                    (void)rhr.readU64(msg.senderUin);
                } else if (rf == 2 && rwt == Wire::LengthDelimited) {
                    (void)rhr.readString(msg.senderUid);
                } else if (rf == 5 && rwt == Wire::Varint) {
                    (void)rhr.readU64(msg.receiverUin);
                } else if (rf == 6 && rwt == Wire::LengthDelimited) {
                    (void)rhr.readString(msg.receiverUid);
                } else if (rf == 7 && rwt == Wire::LengthDelimited) {
                    std::span<const std::uint8_t> c2cSpan;
                    if (!rhr.readBytes(c2cSpan)) {
                        return;
                    }
                    visitFields(c2cSpan, [&](ProtoReader& cr, std::uint32_t cf, ProtoWireType cwt) {
                        if (cf == 6 && cwt == Wire::LengthDelimited) {
                            (void)cr.readString(msg.senderName);
                        } else {
                            (void)cr.skipField(cwt);
                        }
                    });
                } else if (rf == 8 && rwt == Wire::LengthDelimited) {
                    std::span<const std::uint8_t> grpSpan;
                    if (!rhr.readBytes(grpSpan)) {
                        return;
                    }
                    visitFields(grpSpan, [&](ProtoReader& gr, std::uint32_t gf, ProtoWireType gwt) {
                        if (gf == 1 && gwt == Wire::Varint) {
                            (void)gr.readU64(msg.peerUin);
                        } else if (gf == 4 && gwt == Wire::LengthDelimited) {
                            (void)gr.readString(msg.senderCard);
                        } else if (gf == 7 && gwt == Wire::LengthDelimited) {
                            (void)gr.readString(msg.groupName);
                        } else {
                            (void)gr.skipField(gwt);
                        }
                    });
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
                    (void)chr.readU32(msg.contentType);
                } else if (cf == 2 && cwt == Wire::Varint) {
                    (void)chr.readU32(msg.subType);
                } else if (cf == 4 && cwt == Wire::Varint) {
                    (void)chr.readU32(msg.random);
                } else if (cf == 5 && cwt == Wire::Varint) {
                    (void)chr.readU64(msg.sequence);
                } else if (cf == 6 && cwt == Wire::Varint) {
                    (void)chr.readU64(msg.timestamp);
                } else if (cf == 11 && cwt == Wire::Varint) {
                    (void)chr.readU64(msg.clientSequence);
                } else if (cf == 12 && cwt == Wire::Varint) {
                    (void)chr.readU64(msg.messageUid);
                } else {
                    (void)chr.skipField(cwt);
                }
            });
        } else if (field == 3 && wt == Wire::LengthDelimited) {
            (void)reader.readBytes(bodySpan);
        } else {
            (void)reader.skipField(wt);
        }
    });

    if (msg.contentType == 82) {
        msg.chatType = ChatType::Group;
        if (msg.senderName.empty()) {
            msg.senderName = msg.senderCard;
        }
        msg.isOutgoing = (selfUin != 0 && msg.senderUin == selfUin);
    } else if (msg.contentType == 141) {
        msg.chatType = ChatType::Temp;
        msg.isOutgoing = (selfUin != 0 && msg.senderUin == selfUin);
        msg.peerUin = msg.isOutgoing ? msg.receiverUin : msg.senderUin;
        msg.peerUid = msg.isOutgoing ? msg.receiverUid : msg.senderUid;
    } else {
        msg.chatType = ChatType::Private;
        msg.isOutgoing = (selfUin != 0 && msg.senderUin == selfUin);
        msg.peerUin = msg.isOutgoing ? msg.receiverUin : msg.senderUin;
        msg.peerUid = msg.isOutgoing ? msg.receiverUid : msg.senderUid;
    }

    if (bodySpan.empty()) {
        return msg;
    }

    std::span<const std::uint8_t> richTextSpan;
    std::span<const std::uint8_t> msgContentSpan;
    visitFields(bodySpan, [&](ProtoReader& br, std::uint32_t bf, ProtoWireType bwt) {
        if (bf == 1 && bwt == Wire::LengthDelimited) {
            (void)br.readBytes(richTextSpan);
        } else if (bf == 2 && bwt == Wire::LengthDelimited) {
            (void)br.readBytes(msgContentSpan);
        } else {
            (void)br.skipField(bwt);
        }
    });

    if (!richTextSpan.empty()) {
        bool pendingLegacyImage = false;
        visitFields(richTextSpan, [&](ProtoReader& rr, std::uint32_t rf, ProtoWireType rwt) {
            if (rf == 2 && rwt == Wire::LengthDelimited) {
                std::span<const std::uint8_t> elemSpan;
                if (!rr.readBytes(elemSpan)) {
                    return;
                }
                std::uint32_t commonSvc = 0;
                std::uint32_t commonBusi = 0;
                auto parsed = parseSingleElem(elemSpan, commonSvc, commonBusi);
                if (!parsed.has_value()) {
                    return;
                }
                if (commonSvc == 48 && (commonBusi == 10 || commonBusi == 20) && pendingLegacyImage &&
                    !msg.segments.empty() && msg.segments.back().kind == SegmentKind::Image) {
                    mergeImageSegment(msg.segments.back(), *parsed);
                    pendingLegacyImage = false;
                    return;
                }
                pendingLegacyImage = (parsed->kind == SegmentKind::Image && (commonSvc == 0 || commonSvc == 3));
                msg.segments.push_back(std::move(*parsed));
            } else if (rf == 3 && rwt == Wire::LengthDelimited) {  // NotOnlineFile
                std::span<const std::uint8_t> fileSpan;
                if (!rr.readBytes(fileSpan)) {
                    return;
                }
                if (auto seg = parseNotOnlineFile(fileSpan)) {
                    msg.segments.push_back(std::move(*seg));
                }
            } else if (rf == 4 && rwt == Wire::LengthDelimited) {  // Ptt
                std::span<const std::uint8_t> pttSpan;
                if (!rr.readBytes(pttSpan)) {
                    return;
                }
                MessageSegment seg;
                seg.kind = SegmentKind::Record;
                std::vector<std::uint8_t> uuidBytes;
                std::vector<std::uint8_t> md5Bytes;
                visitFields(pttSpan, [&](ProtoReader& pr, std::uint32_t pf, ProtoWireType pwt) {
                    if (pf == 3 && pwt == Wire::LengthDelimited) {
                        (void)pr.readBytesVec(uuidBytes);
                    } else if (pf == 4 && pwt == Wire::LengthDelimited) {
                        (void)pr.readBytesVec(md5Bytes);
                    } else if (pf == 5 && pwt == Wire::LengthDelimited) {
                        (void)pr.readString(seg.fileName);
                    } else if (pf == 6 && pwt == Wire::Varint) {
                        (void)pr.readU64(seg.fileSize);
                    } else if (pf == 19 && pwt == Wire::Varint) {
                        (void)pr.readU32(seg.duration);
                    } else if (pf == 29 && pwt == Wire::Varint) {
                        (void)pr.readU32(seg.subType);
                    } else {
                        (void)pr.skipField(pwt);
                    }
                });
                seg.fileMd5 = bytesToHexLower(md5Bytes);
                seg.fileId = !uuidBytes.empty() ? bytesToUtf8(uuidBytes) : seg.fileMd5;
                msg.segments.push_back(std::move(seg));
            } else {
                (void)rr.skipField(rwt);
            }
        });

        const bool hasFlashImage = std::ranges::any_of(msg.segments, [](const MessageSegment& seg) {
            return seg.kind == SegmentKind::Image && seg.isFlash;
        });
        if (hasFlashImage) {
            std::erase_if(msg.segments, [](const MessageSegment& seg) {
                return seg.kind == SegmentKind::Text &&
                       (seg.text == "[闪照]请使用新版手机QQ查看闪照。" ||
                        seg.text == "[闪照]请使用新版手机QQ查看闪照");
            });
        }
    }

    if (!msgContentSpan.empty() &&
        (msg.contentType == 529 || msg.contentType == 166 || msg.contentType == 141)) {
        visitFields(msgContentSpan, [&](ProtoReader& mr, std::uint32_t mf, ProtoWireType mwt) {
            if (mf == 1 && mwt == Wire::LengthDelimited) {  // FileExtra.file (NotOnlineFile)
                std::span<const std::uint8_t> fileSpan;
                if (!mr.readBytes(fileSpan)) {
                    return;
                }
                if (auto seg = parseNotOnlineFile(fileSpan)) {
                    const bool duplicate = std::ranges::any_of(msg.segments, [&](const MessageSegment& existing) {
                        return existing.kind == SegmentKind::File && existing.fileId == seg->fileId;
                    });
                    if (!duplicate) {
                        msg.segments.push_back(std::move(*seg));
                    }
                }
            } else {
                (void)mr.skipField(mwt);
            }
        });
    }

    return msg;
}

std::expected<BotMessage, std::string> parseCommonMessage(
    std::span<const std::uint8_t> commonMessagePayload,
    std::uint64_t selfUin) {
    if (commonMessagePayload.empty()) {
        return std::unexpected("Empty CommonMessage payload");
    }
    return parseCommonMessageInternal(commonMessagePayload, selfUin);
}

}  // namespace deepsuki::qqnt::protocol
