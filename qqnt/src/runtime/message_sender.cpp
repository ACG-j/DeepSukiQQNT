module deepsuki.qqnt.runtime.message_sender;
import std;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.protocol.message_codec;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.contact_directory;
import deepsuki.qqnt.runtime.media_access;
import deepsuki.qqnt.runtime.media_pipeline;
import deepsuki.qqnt.runtime.message_id_store;
import deepsuki.qqnt.runtime.outbound_types;
import deepsuki.qqnt.runtime.sso_dispatch;
import deepsuki.qqnt.session.bot_session;

namespace deepsuki::qqnt::runtime::detail {
namespace {

std::uint32_t nextRandomU32() {
    static thread_local std::mt19937 rng{std::random_device{}()};
    return rng();
}

std::uint64_t peerUinOf(const protocol::OutboundMessageTarget& target) {
    return target.chatType == protocol::ChatType::Group ? target.groupUin : target.peerUin;
}

bool needsCachedUrlLookup(const protocol::MessageSegment& seg) {
    if (seg.kind != protocol::SegmentKind::Image &&
        seg.kind != protocol::SegmentKind::Record &&
        seg.kind != protocol::SegmentKind::Video) {
        return false;
    }
    if (!seg.preparedElems.empty() || !seg.url.empty() || seg.fileId.empty()) {
        return false;
    }
    if (seg.fileId.starts_with("http://") || seg.fileId.starts_with("https://") ||
        seg.fileId.starts_with("file://") || seg.fileId.starts_with("base64://")) {
        return false;
    }
    std::error_code ec;
    return !std::filesystem::exists(std::filesystem::path(seg.fileId), ec);
}

void collectCachedMediaTargets(
    std::vector<protocol::MessageSegment>& segs,
    std::vector<protocol::MessageSegment*>& out) {
    for (auto& seg : segs) {
        if (needsCachedUrlLookup(seg)) {
            out.push_back(&seg);
        } else if (seg.kind == protocol::SegmentKind::Forward) {
            for (auto& node : seg.forwardNodes) {
                collectCachedMediaTargets(node.content, out);
            }
        }
    }
}

} // namespace

MessageSender::MessageSender(
    std::shared_ptr<ContactDirectory> directory,
    std::shared_ptr<MessageIdStore> messageStore,
    std::stop_token stop,
    std::shared_ptr<MediaAccess> media)
    : directory_(std::move(directory)),
      messageStore_(std::move(messageStore)),
      media_(std::move(media)),
      stop_(std::move(stop)) {}

bool MessageSender::checkOnline(const Callback& callback) const {
    if (directory_->session && directory_->session->isOnline()) {
        return true;
    }
    if (callback) {
        callback(std::unexpected(std::string("BotSession is not online")));
    }
    return false;
}

std::string MessageSender::resolveUid(std::uint64_t uin) const {
    if (uin == directory_->session->uin() && !directory_->session->uid().empty()) {
        return directory_->session->uid();
    }
    return directory_->contacts.resolveUid(uin);
}

bool MessageSender::fillGroupSegmentUids(std::uint64_t groupUin, Segments& segments) const {
    bool anyMissing = false;
    for (auto& seg : segments) {
        if (seg.kind == protocol::SegmentKind::Mention && !seg.mentionAll && seg.targetUin != 0) {
            if (seg.targetUid.empty()) {
                seg.targetUid = resolveUid(seg.targetUin);
            }
            if (seg.text.empty()) {
                if (auto member = directory_->contacts.findGroupMember(groupUin, seg.targetUin)) {
                    const auto& name = member->card.empty() ? member->nickname : member->card;
                    if (!name.empty()) seg.text = name.front() == '@' ? name : "@" + name;
                }
            }
            if (seg.targetUid.empty() ||
                (seg.text.empty() && !directory_->contacts.hasGroupMembers(groupUin))) {
                anyMissing = true;
            }
        } else if (seg.kind == protocol::SegmentKind::Reply && seg.replySenderUin != 0 &&
                   seg.replySenderUid.empty()) {
            seg.replySenderUid = resolveUid(seg.replySenderUin);
            if (seg.replySenderUid.empty()) {
                anyMissing = true;
            }
        }
    }
    return anyMissing;
}

void MessageSender::sendGroupMessage(std::uint64_t groupUin, Segments segments, Callback callback) {
    if (!checkOnline(callback)) return;

    auto weak = weak_from_this();
    Target target;
    target.chatType = protocol::ChatType::Group;
    target.groupUin = groupUin;
    const bool missingUids = fillGroupSegmentUids(groupUin, segments);
    if (missingUids && !directory_->contacts.hasGroupMembers(groupUin)) {
        directory_->fetchGroupMembers(
            groupUin,
            false,
            [weak, target, segments = std::move(segments), callback = std::move(callback)](
                std::expected<std::vector<protocol::BotGroupMember>, std::string>) mutable {
                if (auto sender = weak.lock()) {
                    (void)sender->fillGroupSegmentUids(target.groupUin, segments);
                    prepare(weak, std::move(target), std::move(segments), std::move(callback));
                }
            });
        return;
    }
    prepare(weak, std::move(target), std::move(segments), std::move(callback));
}

void MessageSender::sendPrivateMessage(std::uint64_t userUin, Segments segments, Callback callback) {
    if (!checkOnline(callback)) return;

    auto weak = weak_from_this();
    Target target;
    target.chatType = protocol::ChatType::Private;
    target.peerUin = userUin;
    target.peerUid = resolveUid(userUin);
    if (!target.peerUid.empty()) {
        prepare(weak, std::move(target), std::move(segments), std::move(callback));
        return;
    }

    directory_->fetchFriends(
        false,
        [weak, target = std::move(target), segments = std::move(segments), callback = std::move(callback)](
            std::expected<std::vector<protocol::BotFriend>, std::string> friends) mutable {
            auto sender = weak.lock();
            if (!sender) return;
            if (friends.has_value()) {
                target.peerUid = sender->resolveUid(target.peerUin);
            }
            prepare(weak, std::move(target), std::move(segments), std::move(callback));
        });
}

std::shared_ptr<MessageSender> MessageSender::lockForSend(
    const std::weak_ptr<MessageSender>& weak, const Target& target, const Callback& callback) {
    auto sender = weak.lock();
    if (!sender || sender->stop_.stop_requested()) {
        if (callback) {
            callback(std::unexpected(std::string("BotSession is not online")));
        }
        return {};
    }
    if (!sender->checkOnline(callback)) return {};
    if (target.chatType == protocol::ChatType::Private && target.peerUid.empty()) {
        if (callback) {
            callback(std::unexpected("Cannot resolve UID for user UIN " + std::to_string(target.peerUin)));
        }
        return {};
    }
    return sender;
}

void MessageSender::resolveCachedMediaUrls(
    const std::shared_ptr<MessageSender>& sender,
    std::shared_ptr<Segments> segments,
    std::function<void()> done) {
    auto pending = std::make_shared<std::vector<protocol::MessageSegment*>>();
    collectCachedMediaTargets(*segments, *pending);
    if (pending->empty()) {
        done();
        return;
    }
    auto step = std::make_shared<std::function<void()>>();
    std::weak_ptr<std::function<void()>> weakStep = step;
    auto idx = std::make_shared<std::size_t>(0);
    *step = [sender, segments, pending, idx, weakStep, done = std::move(done)]() mutable {
        while (*idx < pending->size()) {
            auto* seg = (*pending)[(*idx)++];
            std::optional<MessageIdStore::CachedImage> cached;
            if (seg->kind == protocol::SegmentKind::Image) {
                cached = sender->messageStore_->findImage(seg->fileId);
            } else if (seg->kind == protocol::SegmentKind::Record) {
                cached = sender->messageStore_->findRecord(seg->fileId);
            } else if (seg->kind == protocol::SegmentKind::Video) {
                cached = sender->messageStore_->findVideo(seg->fileId);
            }
            if (!cached.has_value()) {
                continue;
            }
            if (!sender->media_) {
                if (!cached->segment.url.empty()) seg->url = cached->segment.url;
                continue;
            }
            const bool isGroup = cached->chatType == protocol::ChatType::Group;
            const std::string fallbackUrl = cached->segment.url;
            auto onUrl = [seg, fallbackUrl, next = weakStep.lock()](std::string url) {
                if (!url.empty()) seg->url = std::move(url);
                else if (!fallbackUrl.empty()) seg->url = fallbackUrl;
                if (next) (*next)();
            };
            if (seg->kind == protocol::SegmentKind::Image) {
                sender->media_->resolveImageDownloadUrl(isGroup, cached->peerUin, std::move(cached->segment), std::move(onUrl));
            } else if (seg->kind == protocol::SegmentKind::Record) {
                sender->media_->resolveRecordDownloadUrl(isGroup, cached->peerUin, std::move(cached->segment), std::move(onUrl));
            } else {
                sender->media_->resolveVideoDownloadUrl(isGroup, cached->peerUin, std::move(cached->segment), std::move(onUrl));
            }
            return;
        }
        done();
    };
    (*step)();
}

void MessageSender::prepare(
    std::weak_ptr<MessageSender> weak, Target target, Segments segments, Callback callback) {
    auto sender = lockForSend(weak, target, callback);
    if (!sender) return;

    auto segHolder = std::make_shared<Segments>(std::move(segments));
    resolveCachedMediaUrls(sender, segHolder, [weak, sender, target = std::move(target), segHolder, callback = std::move(callback)]() mutable {
        prepareOutboundSegments(
            sender->directory_->session,
            target.chatType,
            peerUinOf(target),
            target.peerUid,
            std::move(*segHolder),
            // As in the original lookup, keep the sender (and its history) pinned
            // for media preparation. The SSO reply itself only retains a weak lock.
            [sender](std::int64_t id) -> std::optional<CachedOutboundMessage> {
                auto rec = sender->messageStore_->findById(id);
                if (!rec.has_value()) {
                    return std::nullopt;
                }
                CachedOutboundMessage cached;
                cached.senderUin = rec->senderUin;
                cached.senderUid = rec->senderUid;
                cached.senderName = rec->senderName;
                cached.time = rec->timestamp;
                cached.segments = rec->segments;
                return cached;
            },
            [weak, target, callback = std::move(callback)](
                std::expected<PreparedOutbound, std::string> prepared) mutable {
                // Preparation errors and upload-only success precede the second
                // online/stop check, just as in the original send paths.
                if (!prepared.has_value()) {
                    if (callback) {
                        callback(std::unexpected(prepared.error()));
                    }
                    return;
                }
                if (prepared->alreadySent.has_value()) {
                    std::erase_if(prepared->segments, [](const protocol::MessageSegment& seg) {
                        return seg.kind == protocol::SegmentKind::File;
                    });
                    if (prepared->segments.empty()) {
                        if (callback) {
                            SentMessageInfo info;
                            info.protocolResult = *prepared->alreadySent;
                            callback(std::move(info));
                        }
                        return;
                    }
                }
                sendPrepared(weak, std::move(target), std::move(prepared->segments), std::move(callback));
            });
    });
}

void MessageSender::sendPrepared(
    std::weak_ptr<MessageSender> weak, Target target, Segments segments, Callback callback) {
    auto sender = lockForSend(weak, target, callback);
    if (!sender) return;

    const std::uint64_t clientSeq = ++sender->clientSequence_;
    const std::uint32_t random = nextRandomU32();
    auto payload = protocol::buildSendMsgRequest(target, segments, clientSeq, random);
    sender->directory_->session->sendSsoRequest(
        makeDefaultSsoOptions("MessageSvc.PbSendMsg", std::move(payload)),
        [weak, target = std::move(target), segments = std::move(segments), clientSeq, random,
         callback = std::move(callback)](std::expected<codec::SsoResponse, msf::SsoError> resp) mutable {
            if (!callback) return;
            // Once dispatched, a live sender handles the reply even if stop
            // has been requested; an expired sender drops it silently.
            if (auto locked = weak.lock()) {
                locked->handleResponse(target, std::move(segments), clientSeq, random, std::move(resp), callback);
            }
        });
}

void MessageSender::handleResponse(
    const Target& target,
    Segments segments,
    std::uint64_t clientSeq,
    std::uint32_t random,
    std::expected<codec::SsoResponse, msf::SsoError> resp,
    const Callback& callback) {
    if (!resp.has_value()) {
        callback(std::unexpected(resp.error().message));
        return;
    }
    if (resp->retcode != 0) {
        callback(std::unexpected("PbSendMsg failed with retcode " + std::to_string(resp->retcode)));
        return;
    }
    auto parsed = protocol::parseSendMsgResponse(resp->payload);
    if (!parsed.has_value()) {
        callback(std::unexpected(parsed.error()));
        return;
    }
    if (parsed->result != 0) {
        callback(std::unexpected(
            "PbSendMsg rejected with result " + std::to_string(parsed->result) +
            (parsed->errorMessage.empty() ? "" : ": " + parsed->errorMessage)));
        return;
    }
    parsed->random = random;
    if (parsed->clientSequence == 0) {
        parsed->clientSequence = clientSeq;
    }
    if (parsed->timestamp == 0) {
        parsed->timestamp = static_cast<std::uint64_t>(std::time(nullptr));
    }

    protocol::BotMessage localMsg;
    localMsg.chatType = target.chatType;
    localMsg.peerUin = peerUinOf(target);
    localMsg.senderUin = directory_->session->uin();
    localMsg.senderUid = directory_->session->uid();
    if (target.chatType == protocol::ChatType::Private) {
        localMsg.peerUid = target.peerUid;
        localMsg.receiverUin = target.peerUin;
        localMsg.receiverUid = target.peerUid;
    }
    localMsg.sequence = parsed->sequence;
    localMsg.clientSequence = parsed->clientSequence;
    localMsg.random = random;
    localMsg.timestamp = parsed->timestamp;
    localMsg.isOutgoing = true;
    localMsg.segments = std::move(segments);

    SentMessageInfo out;
    out.messageId = messageStore_->record(localMsg);
    out.protocolResult = *parsed;
    callback(std::move(out));
}

} // namespace deepsuki::qqnt::runtime::detail
