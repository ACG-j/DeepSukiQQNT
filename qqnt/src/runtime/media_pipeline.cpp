module;
// MinGW needs the header here to emit make_shared's tag as COMDAT.
#include <memory>

module deepsuki.qqnt.runtime.media_pipeline;
import std;
import deepsuki.qqnt.net.resource_loader;
import deepsuki.qqnt.platform.profile;
import deepsuki.qqnt.protocol.long_msg;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.forward_images;
import deepsuki.qqnt.runtime.forward_sources;
import deepsuki.qqnt.runtime.media_upload;
import deepsuki.qqnt.runtime.outbound_image;
import deepsuki.qqnt.runtime.outbound_types;
import deepsuki.qqnt.session.bot_session;

namespace deepsuki::qqnt::runtime {
namespace {

constexpr std::size_t kMaxForwardDepth = 4;

std::string formatForwardPreviewLine(const protocol::ForwardNode& node) {
    std::string line = node.name + ": ";
    for (const auto& part : node.content) {
        switch (part.kind) {
            case protocol::SegmentKind::Text: line += part.text; break;
            case protocol::SegmentKind::Mention:
                line += part.text.empty() ? ("@" + std::to_string(part.targetUin)) : part.text;
                break;
            case protocol::SegmentKind::Image:
                line += part.summary.empty() ? "[图片]" : part.summary;
                break;
            case protocol::SegmentKind::Record: line += "[语音]"; break;
            case protocol::SegmentKind::Video: line += "[视频]"; break;
            case protocol::SegmentKind::File:
                line += "[文件]" + part.fileName;
                break;
            case protocol::SegmentKind::Forward: line += "[聊天记录]"; break;
            case protocol::SegmentKind::Face:
                line += part.summary.empty() ? "[表情]" : part.summary;
                break;
            case protocol::SegmentKind::MarketFace:
                line += part.summary.empty() ? "[商城表情]" : part.summary;
                break;
            case protocol::SegmentKind::Dice: line += "[骰子]"; break;
            case protocol::SegmentKind::Rps: line += "[猜拳]"; break;
            default: break;
        }
    }
    return line;
}

void prepareForwardSegment(
    const std::shared_ptr<session::BotSession>& session,
    protocol::ChatType chatType,
    std::uint64_t peerUin,
    const std::string& peerUid,
    const std::function<std::optional<CachedOutboundMessage>(std::int64_t)>& lookup,
    std::size_t depth,
    protocol::MessageSegment& seg,
    std::function<void(std::expected<void, std::string>)> callback) {
    if (!seg.preparedElems.empty()) {
        callback({});
        return;
    }
    if (!seg.fileId.empty()) {
        std::vector<std::string> preview = {seg.summary.empty() ? "[聊天记录]" : seg.summary};
        auto elem = protocol::buildForwardRichMsgElem(seg.fileId, preview);
        if (elem.empty()) {
            callback(std::unexpected(std::string("could not build forward card")));
            return;
        }
        seg.preparedElems = {std::move(elem)};
        callback({});
        return;
    }
    if (depth >= kMaxForwardDepth) {
        callback(std::unexpected(std::string("forward nesting exceeds maximum depth")));
        return;
    }
    auto nodes = std::move(seg.forwardNodes);
    if (nodes.empty()) {
        callback(std::unexpected(std::string("forward message has no nodes")));
        return;
    }
    if (!session) {
        callback(std::unexpected(std::string("BotSession is unavailable")));
        return;
    }
    auto inlineNodes = detail::resolveForwardSources(nodes, session->uin(), session->uid(), lookup);
    auto nodesPtr = std::make_shared<std::vector<protocol::ForwardNode>>(std::move(nodes));
    auto inlinePtr = std::make_shared<std::vector<std::size_t>>(std::move(inlineNodes));
    auto nested = std::make_shared<std::vector<protocol::MessageSegment*>>();
    for (const auto idx : *inlinePtr) {
        for (auto& part : (*nodesPtr)[idx].content) {
            if (part.kind == protocol::SegmentKind::Forward && part.preparedElems.empty()) {
                nested->push_back(&part);
            }
        }
    }

    auto finishNodes = [session, chatType, peerUin, peerUid, nodesPtr, inlinePtr, &seg, callback]() mutable {
        detail::prepareForwardImages(
            std::move(*nodesPtr), std::move(*inlinePtr),
            [session, chatType, peerUin, peerUid](auto& part, auto done) {
                detail::uploadRich(session, chatType == protocol::ChatType::Group, peerUin, peerUid, part, std::move(done));
            },
            [session, chatType, peerUin, peerUid, &seg, callback = std::move(callback)](auto prepared) mutable {
                if (!prepared.has_value()) {
                    callback(std::unexpected(prepared.error()));
                    return;
                }
                const bool isGroup = chatType == protocol::ChatType::Group;
                const std::uint32_t platform = session->clientProfile().osName == "Linux" ? 6U : 3U;
                auto payload = protocol::buildLongMsgSendRequest(
                    isGroup, peerUid, isGroup ? peerUin : 0, *prepared, platform);
                std::vector<std::string> previews;
                previews.reserve(prepared->size());
                for (const auto& node : *prepared) {
                    previews.push_back(formatForwardPreviewLine(node));
                }
                detail::sendMediaRequest(
                    session, "trpc.group.long_msg_interface.MsgService.SsoSendLongMsg", std::move(payload),
                    [&seg, previews = std::move(previews), callback = std::move(callback)](auto body) mutable {
                        if (!body.has_value()) {
                            callback(std::unexpected(body.error()));
                            return;
                        }
                        auto resId = protocol::parseLongMsgSendResponse(*body);
                        if (!resId.has_value()) {
                            callback(std::unexpected(resId.error()));
                            return;
                        }
                        auto elem = protocol::buildForwardRichMsgElem(*resId, previews);
                        if (elem.empty()) {
                            callback(std::unexpected(std::string("could not build forward card")));
                            return;
                        }
                        seg.fileId = *resId;
                        seg.preparedElems = {std::move(elem)};
                        callback({});
                    });
            });
    };

    if (nested->empty()) {
        finishNodes();
        return;
    }
    auto stepNested = std::make_shared<std::function<void()>>();
    std::weak_ptr<std::function<void()>> weakNested = stepNested;
    auto nestedIdx = std::make_shared<std::size_t>(0);
    *stepNested = [session, chatType, peerUin, peerUid, lookup, depth, nested, nestedIdx,
                   weakNested, finishNodes = std::move(finishNodes), callback]() mutable {
        if (*nestedIdx >= nested->size()) {
            finishNodes();
            return;
        }
        auto* child = (*nested)[(*nestedIdx)++];
        prepareForwardSegment(
            session, chatType, peerUin, peerUid, lookup, depth + 1, *child,
            [next = weakNested.lock(), callback](std::expected<void, std::string> res) {
                if (!res.has_value()) {
                    callback(std::unexpected(res.error()));
                    return;
                }
                if (next) (*next)();
            });
    };
    (*stepNested)();
}

} // namespace

void prepareOutboundSegments(
    const std::shared_ptr<session::BotSession>& session,
    protocol::ChatType chatType,
    std::uint64_t peerUin,
    std::string peerUid,
    std::vector<protocol::MessageSegment> segments,
    std::function<std::optional<CachedOutboundMessage>(std::int64_t)> lookup,
    std::function<void(std::expected<PreparedOutbound, std::string>)> callback) {
    auto state = std::make_shared<PreparedOutbound>();
    state->segments = std::move(segments);
    auto index = std::make_shared<std::size_t>(0);
    auto step = std::make_shared<std::function<void()>>();
    const std::weak_ptr<std::function<void()>> weakStep = step;
    *step = [=]() mutable {
        if (*index >= state->segments.size()) {
            callback(*state);
            return;
        }
        auto& seg = state->segments[*index];
        auto next = [index, step = weakStep.lock()] {
            if (!step) return;
            ++(*index);
            (*step)();
        };
        if (seg.kind == protocol::SegmentKind::Image || seg.kind == protocol::SegmentKind::Record ||
            seg.kind == protocol::SegmentKind::Video) {
            if (!seg.preparedElems.empty()) {
                next();
                return;
            }
            detail::uploadRich(session, chatType == protocol::ChatType::Group, peerUin, peerUid, seg,
                       [=](auto done) {
                           if (!done.has_value()) {
                               callback(std::unexpected(done.error()));
                               return;
                           }
                           next();
                       });
            return;
        }
        if (seg.kind == protocol::SegmentKind::File) {
            const std::string ref = !seg.fileId.empty() ? seg.fileId : seg.url;
            net::loadResource(session->eventLoop(), ref, [=, &seg](auto bytes) mutable {
                if (!bytes.has_value()) {
                    callback(std::unexpected(bytes.error()));
                    return;
                }
                const std::string name = seg.fileName.empty() ? detail::fileNameOf(ref) : seg.fileName;
                if (chatType == protocol::ChatType::Group) {
                    uploadGroupFileBytes(session, peerUin, "/", name, std::move(*bytes), [=, &seg](auto id) mutable {
                        if (!id.has_value()) {
                            callback(std::unexpected(id.error()));
                            return;
                        }
                        seg.fileId = *id;
                        seg.fileName = name;
                        protocol::SendMessageResult sent;
                        sent.result = 0;
                        state->alreadySent = sent;
                        next();
                    });
                } else {
                    uploadPrivateFileBytes(session, peerUin, peerUid, name, std::move(*bytes), [=, &seg](auto sent) mutable {
                        if (!sent.has_value()) {
                            callback(std::unexpected(sent.error()));
                            return;
                        }
                        seg.fileId = sent->fileId;
                        seg.fileName = name;
                        state->alreadySent = sent->sent;
                        next();
                    });
                }
            }, session->httpProxy());
            return;
        }
        if (seg.kind == protocol::SegmentKind::Forward && seg.preparedElems.empty()) {
            prepareForwardSegment(
                session, chatType, peerUin, peerUid, lookup, 0, seg,
                [=](std::expected<void, std::string> res) {
                    if (!res.has_value()) {
                        callback(std::unexpected(res.error()));
                        return;
                    }
                    next();
                });
            return;
        }
        next();
    };
    (*step)();
}

} // namespace deepsuki::qqnt::runtime
