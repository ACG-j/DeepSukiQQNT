module;

module deepsuki.qqnt.protocol.long_msg;
import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.message_codec;
import deepsuki.qqnt.protocol.proto_fields;

import mcpplibs.mwrap.zlib;
import nlohmann.json;
import mcpplibs.mwrap.openssl;

using namespace mcpplibs::mwrap::zlib::macros;
using namespace mcpplibs::mwrap::openssl::macros;

namespace deepsuki::qqnt::protocol {
namespace {

using codec::ProtoReader;
using codec::ProtoWriter;
using proto_fields::visitFields;

std::vector<std::uint8_t> buildOneCommonMessage(
    const ForwardNode& node, bool isGroup, std::uint64_t groupUin, std::uint64_t clientSequence) {
    ProtoWriter msg;
    msg.nestedField(
        1,
        [&](ProtoWriter& routing) {
            routing.varintFieldIfNonZero(1, node.uin);
            routing.stringField(2, node.uid);
            if (isGroup) {
                routing.nestedField(
                    8,
                    [&](ProtoWriter& group) {
                        group.varintField(1, groupUin);
                        group.stringField(4, node.name);
                        group.varintField(5, 2);
                    },
                    true);
            } else {
                routing.nestedField(
                    7,
                    [&](ProtoWriter& c2c) { c2c.stringField(6, node.name); },
                    true);
            }
        },
        true);
    msg.nestedField(
        2,
        [&](ProtoWriter& head) {
            head.varintField(1, isGroup ? 82U : 166U);
            head.varintField(6, node.time == 0 ? static_cast<std::uint64_t>(std::time(nullptr)) : node.time);
            head.varintField(11, clientSequence);
        },
        true);
    msg.nestedField(
        3,
        [&](ProtoWriter& body) {
            ProtoWriter rich;
            std::size_t recordCount = 0;
            std::span<const std::uint8_t> voiceCompat;
            for (const auto& seg : node.content) {
                if (seg.kind == SegmentKind::Record) {
                    ++recordCount;
                    if (!seg.preparedRichText.empty()) {
                        voiceCompat = seg.preparedRichText;
                    }
                }
                if (!seg.preparedElems.empty()) {
                    for (const auto& elem : seg.preparedElems) {
                        rich.messageField(2, elem);
                    }
                } else if (!seg.rawElem.empty()) {
                    rich.messageField(2, seg.rawElem);
                } else {
                    for (const auto& elem : encodeSegmentElems(seg, isGroup)) {
                        rich.messageField(2, elem);
                    }
                }
            }
            auto richBytes = rich.take();
            if (!isGroup && recordCount == 1 && !voiceCompat.empty()) {
                richBytes.insert(richBytes.end(), voiceCompat.begin(), voiceCompat.end());
            }
            body.messageField(1, richBytes);
        },
        true);
    return msg.take();
}

} // namespace

std::vector<std::uint8_t> gzipCompress(std::span<const std::uint8_t> data) {
    z_stream stream{};
    if (deflateInit2_(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY, ZLIB_VERSION, static_cast<int>(sizeof(z_stream))) != Z_OK) {
        return {};
    }
    stream.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(data.data()));
    stream.avail_in = static_cast<uInt>(data.size());
    std::vector<std::uint8_t> out(deflateBound(&stream, static_cast<uLong>(data.size())));
    stream.next_out = out.data();
    stream.avail_out = static_cast<uInt>(out.size());
    const int rc = deflate(&stream, Z_FINISH);
    const auto produced = static_cast<std::size_t>(stream.total_out);
    deflateEnd(&stream);
    if (rc != Z_STREAM_END) {
        return {};
    }
    out.resize(produced);
    return out;
}

std::expected<std::vector<std::uint8_t>, std::string> gzipDecompress(std::span<const std::uint8_t> data) {
    z_stream stream{};
    if (inflateInit2_(&stream, 15 + 16, ZLIB_VERSION, static_cast<int>(sizeof(z_stream))) != Z_OK) {
        return std::unexpected(std::string("gzip init failed"));
    }
    stream.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(data.data()));
    stream.avail_in = static_cast<uInt>(data.size());
    std::vector<std::uint8_t> out;
    std::uint8_t buf[4096];
    int rc = Z_OK;
    while (rc == Z_OK) {
        stream.next_out = buf;
        stream.avail_out = sizeof(buf);
        rc = inflate(&stream, Z_NO_FLUSH);
        const auto n = sizeof(buf) - stream.avail_out;
        out.insert(out.end(), buf, buf + n);
        if (out.size() > 16U * 1024U * 1024U) {
            inflateEnd(&stream);
            return std::unexpected(std::string("gzip payload exceeds 16 MiB"));
        }
    }
    inflateEnd(&stream);
    if (rc != Z_STREAM_END) {
        return std::unexpected(std::string("gzip inflate failed"));
    }
    return out;
}

std::vector<std::uint8_t> buildLongMsgSendRequest(
    bool isGroup,
    std::string_view peerUid,
    std::uint64_t groupUin,
    std::span<const ForwardNode> nodes,
    std::uint32_t platform) {
    ProtoWriter transmit;
    transmit.nestedField(
        2,
        [&](ProtoWriter& item) {
            item.stringField(1, "MultiMsg");
            item.nestedField(
                2,
                [&](ProtoWriter& buffer) {
                    for (std::size_t i = 0; i < nodes.size(); ++i) {
                        buffer.messageField(1, buildOneCommonMessage(nodes[i], isGroup, groupUin, 10000 + i));
                    }
                },
                true);
        },
        true);
    const auto compressed = gzipCompress(transmit.data());
    ProtoWriter req;
    req.nestedField(
        2,
        [&](ProtoWriter& send) {
            send.varintField(1, isGroup ? 3U : 1U);
            send.nestedField(
                2,
                [&](ProtoWriter& peer) { peer.stringField(2, peerUid); },
                true);
            if (isGroup) {
                send.varintField(3, groupUin);
            }
            send.bytesField(4, compressed);
        },
        true);
    req.nestedField(
        15,
        [&](ProtoWriter& attr) {
            attr.varintField(1, 4);
            attr.varintField(2, 1);
            attr.varintField(3, platform == 0 ? 6U : platform);
            attr.varintField(4, 0);
        },
        true);
    return req.take();
}

std::expected<std::string, std::string> parseLongMsgSendResponse(std::span<const std::uint8_t> payload) {
    std::string resId;
    visitFields(payload, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 2 && wt == 2) {
            std::span<const std::uint8_t> send;
            if (!reader.readBytes(send)) return;
            visitFields(send, [&](ProtoReader& sr, std::uint32_t sf, std::uint32_t swt) {
                if (sf == 3 && swt == 2) (void)sr.readString(resId);
                else (void)sr.skipField(swt);
            });
        } else {
            (void)reader.skipField(wt);
        }
    });
    if (resId.empty()) {
        return std::unexpected(std::string("long message response did not include a res id"));
    }
    return resId;
}

std::vector<std::uint8_t> buildLongMsgRecvRequest(bool isGroup, std::string_view peerUid, std::string_view resId) {
    (void)isGroup;
    ProtoWriter req;
    req.nestedField(
        1,
        [&](ProtoWriter& recv) {
            recv.nestedField(
                1,
                [&](ProtoWriter& peer) { peer.stringField(2, peerUid); },
                true);
            recv.stringField(2, resId);
            recv.varintField(3, 1U);  // acquire = true
        },
        true);
    req.nestedField(
        15,
        [](ProtoWriter& attr) {
            attr.varintField(1, 2);
            attr.varintField(2, 0);
            attr.varintField(3, 0);
            attr.varintField(4, 0);
        },
        true);
    return req.take();
}

std::expected<std::vector<BotMessage>, std::string> parseLongMsgRecvResponse(
    std::span<const std::uint8_t> payload,
    std::uint64_t selfUin) {
    std::vector<std::uint8_t> compressed;
    visitFields(payload, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 1 && wt == 2) {
            std::span<const std::uint8_t> recv;
            if (!reader.readBytes(recv)) return;
            visitFields(recv, [&](ProtoReader& rr, std::uint32_t rf, std::uint32_t rwt) {
                if (rf == 4 && rwt == 2) (void)rr.readBytesVec(compressed);
                else (void)rr.skipField(rwt);
            });
        } else {
            (void)reader.skipField(wt);
        }
    });
    if (compressed.empty()) {
        return std::unexpected(std::string("long message response did not include a payload"));
    }
    auto plain = gzipDecompress(compressed);
    if (!plain.has_value()) {
        return std::unexpected(plain.error());
    }
    std::vector<BotMessage> messages;
    visitFields(*plain, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field != 2 || wt != 2) {
            (void)reader.skipField(wt);
            return;
        }
        std::span<const std::uint8_t> item;
        if (!reader.readBytes(item)) return;
        visitFields(item, [&](ProtoReader& ir, std::uint32_t inf, std::uint32_t iwt) {
            if (inf != 2 || iwt != 2) {
                (void)ir.skipField(iwt);
                return;
            }
            std::span<const std::uint8_t> buffer;
            if (!ir.readBytes(buffer)) return;
            visitFields(buffer, [&](ProtoReader& br, std::uint32_t bf, std::uint32_t bwt) {
                if (bf == 1 && bwt == 2) {
                    std::span<const std::uint8_t> common;
                    if (!br.readBytes(common)) return;
                    if (auto parsed = parseCommonMessage(common, selfUin); parsed.has_value()) {
                        messages.push_back(std::move(*parsed));
                    }
                } else {
                    (void)br.skipField(bwt);
                }
            });
        });
    });
    return messages;
}

std::vector<std::uint8_t> buildForwardRichMsgElem(std::string_view resId, std::span<const std::string> previews) {
    std::array<unsigned char, 16> random{};
    if (RAND_bytes(random.data(), static_cast<int>(random.size())) != 1) return {};
    random[6] = static_cast<unsigned char>((random[6] & 0x0fU) | 0x40U);
    random[8] = static_cast<unsigned char>((random[8] & 0x3fU) | 0x80U);
    constexpr char hex[] = "0123456789abcdef";
    std::string id;
    for (std::size_t i = 0; i < random.size(); ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) id.push_back('-');
        id.push_back(hex[random[i] >> 4]);
        id.push_back(hex[random[i] & 0x0f]);
    }
    nlohmann::json news = nlohmann::json::array();
    for (std::size_t i = 0; i < std::min<std::size_t>(previews.size(), 4); ++i) {
        news.push_back({{"text", previews[i]}});
    }
    const nlohmann::json extra = {{"filename", id}, {"tsum", previews.size()}};
    const nlohmann::json card = {
        {"app", "com.tencent.multimsg"},
        {"config", {{"autosize", 1}, {"forward", 1}, {"round", 1}, {"type", "normal"}, {"width", 300}}},
        {"meta", {{"detail", {{"news", news}, {"resid", std::string(resId)}, {"source", "聊天记录"},
                              {"summary", "查看" + std::to_string(previews.size()) + "条转发消息"}, {"uniseq", id}}}}},
        {"desc", "[聊天记录]"}, {"extra", extra.dump()}, {"prompt", "[聊天记录]"},
        {"ver", "0.0.0.5"}, {"view", "contact"},
    };
    auto elems = encodeSegmentElems(MessageSegment::makeLightApp(card.dump()), false);
    return elems.empty() ? std::vector<std::uint8_t>{} : std::move(elems.front());
}

} // namespace deepsuki::qqnt::protocol
