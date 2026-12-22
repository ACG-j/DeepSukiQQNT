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
        if (seg.kind == protocol::SegmentKind::Dice || seg.kind == protocol::SegmentKind::Rps) {
            callback(std::unexpected(
                std::string("native dice/rps element encoding is not verified")));
            return;
        }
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
            if (!seg.fileId.empty()) {
                std::vector<std::string> preview = {seg.summary.empty() ? "[聊天记录]" : seg.summary};
                auto elem = protocol::buildForwardRichMsgElem(seg.fileId, preview);
                if (elem.empty()) {
                    callback(std::unexpected(std::string("could not build forward card")));
                    return;
                }
                seg.preparedElems = {std::move(elem)};
                next();
                return;
            }
            auto nodes = std::move(seg.forwardNodes);
            if (nodes.empty()) {
                callback(std::unexpected(std::string("forward message has no nodes")));
                return;
            }
            auto inlineNodes = detail::resolveForwardSources(nodes, session->uin(), session->uid(), lookup);
            detail::prepareForwardImages(
                std::move(nodes), std::move(inlineNodes),
                [session, chatType, peerUin, peerUid](auto& part, auto done) {
                    detail::uploadRich(session, chatType == protocol::ChatType::Group, peerUin, peerUid, part, std::move(done));
                },
                [=, &seg](auto prepared) {
                    if (!prepared.has_value()) {
                        callback(std::unexpected(prepared.error()));
                        return;
                    }
                    const bool isGroup = chatType == protocol::ChatType::Group;
                    const std::uint32_t platform = session->clientProfile().osName == "Linux" ? 6U : 3U;
                    auto payload = protocol::buildLongMsgSendRequest(
                        isGroup, peerUid, isGroup ? peerUin : 0, *prepared, platform);
                    std::vector<std::string> previews;
                    for (const auto& node : *prepared) {
                        std::string line = node.name + ": ";
                        for (const auto& part : node.content) {
                            if (part.kind == protocol::SegmentKind::Text) line += part.text;
                        }
                        previews.push_back(std::move(line));
                    }
                    detail::sendMediaRequest(session, "trpc.group.long_msg_interface.MsgService.SsoSendLongMsg", std::move(payload),
                        [=, &seg, previews = std::move(previews)](auto body) {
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
                            next();
                        });
                });
            return;
        }
        next();
    };
    (*step)();
}

} // namespace deepsuki::qqnt::runtime
