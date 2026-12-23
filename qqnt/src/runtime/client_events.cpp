module deepsuki.qqnt.runtime.client_events;
import std;
import deepsuki.qqnt;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.logging.console_logger;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.protocol.message_codec;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.push_events;
import deepsuki.qqnt.protocol.rich_media;
import deepsuki.qqnt.runtime.bot_client_callbacks;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.contact_directory;
import deepsuki.qqnt.runtime.media_access;
import deepsuki.qqnt.runtime.message_enrichment;
import deepsuki.qqnt.runtime.message_id_store;
import deepsuki.qqnt.runtime.message_sender;
import deepsuki.qqnt.runtime.sso_dispatch;
import deepsuki.qqnt.session.bot_session;
import deepsuki.qqnt.session.bot_session_types;
import deepsuki.qqnt.session.qr_login_state;

namespace deepsuki::qqnt::runtime::detail {

namespace {

std::string trimAscii(std::string_view text) {
    while (!text.empty() &&
           (text.front() == ' ' || text.front() == '\t' || text.front() == '\n' || text.front() == '\r')) {
        text.remove_prefix(1);
    }
    while (!text.empty() &&
           (text.back() == ' ' || text.back() == '\t' || text.back() == '\n' || text.back() == '\r')) {
        text.remove_suffix(1);
    }
    return std::string(text);
}

bool isSukiCommand(const protocol::BotMessage& message) {
    std::string text;
    bool sawText = false;
    for (const auto& segment : message.segments) {
        if (segment.kind == protocol::SegmentKind::Reply) {
            continue;
        }
        if (segment.kind != protocol::SegmentKind::Text) {
            return false;
        }
        text += segment.text;
        sawText = true;
    }
    return sawText && trimAscii(text) == "#suki";
}

std::string formatOnlineDuration(std::chrono::seconds elapsed) {
    auto total = elapsed.count();
    if (total < 0) {
        total = 0;
    }
    const auto hours = total / 3600;
    const auto minutes = (total % 3600) / 60;
    const auto seconds = total % 60;
    std::string out;
    if (hours != 0) {
        out += std::to_string(hours) + "小时";
    }
    if (hours != 0 || minutes != 0) {
        out += std::to_string(minutes) + "分";
    }
    out += std::to_string(seconds) + "秒";
    return out;
}

std::string detectImageExtension(std::span<const std::uint8_t> bytes, std::string_view fallbackName) {
    if (auto probed = protocol::probeImage(bytes); probed.has_value() && !probed->extension.empty()) {
        return probed->extension;
    }
    if (bytes.size() >= 12 && bytes[0] == 'R' && bytes[1] == 'I' && bytes[2] == 'F' && bytes[3] == 'F' &&
        bytes[8] == 'W' && bytes[9] == 'E' && bytes[10] == 'B' && bytes[11] == 'P') {
        return "webp";
    }
    const auto dot = fallbackName.rfind('.');
    if (dot != std::string_view::npos && dot + 1 < fallbackName.size()) {
        const auto ext = fallbackName.substr(dot + 1);
        const bool ok = ext.size() <= 5 && std::ranges::all_of(ext, [](unsigned char ch) {
            return std::isalnum(ch) != 0;
        });
        if (ok) return std::string(ext);
    }
    return "jpg";
}

std::expected<void, std::string> writeBytesToFile(const std::filesystem::path& path,
                                                  std::span<const std::uint8_t> bytes) {
    std::error_code ec;
    if (const auto parent = path.parent_path(); !parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        if (ec) return std::unexpected("create directory failed: " + ec.message());
    }
    const auto tmp = std::filesystem::path(path.string() + ".tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return std::unexpected("open temp file failed: " + tmp.string());
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        out.flush();
        if (!out) {
            std::filesystem::remove(tmp, ec);
            return std::unexpected("write temp file failed: " + tmp.string());
        }
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return std::unexpected("rename temp file failed: " + path.string());
    }
    return {};
}

}  // namespace

ClientEvents::ClientEvents(std::shared_ptr<ContactDirectory> directory, std::shared_ptr<MessageIdStore> store,
                           std::shared_ptr<MessageSender> sender, std::shared_ptr<MediaAccess> media,
                           std::stop_token stop)
    : directory_(std::move(directory)), store_(std::move(store)), sender_(std::move(sender)),
      media_(std::move(media)), stop_(std::move(stop)) {}

void ClientEvents::setCallbacks(BotClientCallbacks callbacks) {
    std::lock_guard lock(cbMutex);
    listeners[0] = std::move(callbacks);
}

std::uint64_t ClientEvents::addListener(BotClientCallbacks callbacks) {
    std::lock_guard lock(cbMutex);
    const std::uint64_t id = nextListenerId++;
    listeners.emplace(id, std::move(callbacks));
    return id;
}

void ClientEvents::removeListener(std::uint64_t listenerId) {
    std::lock_guard lock(cbMutex);
    listeners.erase(listenerId);
}

void ClientEvents::setSukiCommandEnabled(bool enabled) {
    sukiCommandEnabled_.store(enabled);
}

bool ClientEvents::sukiCommandEnabled() const noexcept {
    return sukiCommandEnabled_.load();
}

void ClientEvents::setFlashSaveDir(std::string dir) {
    std::lock_guard lock(flashSaveMutex_);
    flashSaveDir_ = std::move(dir);
}

std::string ClientEvents::flashSaveDir() const {
    std::lock_guard lock(flashSaveMutex_);
    return flashSaveDir_;
}

void ClientEvents::saveFlashImages(const protocol::BotMessage& message, std::int64_t messageId) {
    const std::string dir = flashSaveDir();
    if (dir.empty() || stop_.stop_requested() || !media_) return;
    const bool isGroup = message.chatType == protocol::ChatType::Group;
    const std::string_view scene =
        isGroup ? "group" : (message.chatType == protocol::ChatType::Temp ? "temp" : "private");
    for (std::size_t idx = 0; idx < message.segments.size(); ++idx) {
        const auto& seg = message.segments[idx];
        if (seg.kind != protocol::SegmentKind::Image || !seg.isFlash) continue;
        std::string baseName = std::string(scene) + "_" + std::to_string(message.peerUin) + "_" +
                               std::to_string(message.senderUin) + "_" + std::to_string(message.timestamp) +
                               "_" + std::to_string(messageId) + "_" + std::to_string(idx);
        if (!seg.fileMd5.empty()) {
            baseName.push_back('_');
            for (const unsigned char ch : seg.fileMd5.substr(0, 8)) {
                if (std::isalnum(ch) != 0) baseName.push_back(static_cast<char>(ch));
            }
        }
        media_->resolveImageDownloadUrl(
            isGroup, message.peerUin, seg,
            [weak = weak_from_this(), dir, baseName = std::move(baseName),
             fileName = seg.fileName](std::string url) mutable {
                auto self = weak.lock();
                if (!self || self->stop_.stop_requested()) return;
                if (url.empty()) {
                    logging::console().warn("flash", "flash image download URL is empty");
                    return;
                }
                self->media_->downloadMediaUrl(
                    std::move(url),
                    [weak, dir = std::move(dir), baseName = std::move(baseName),
                     fileName = std::move(fileName)](std::expected<std::vector<std::uint8_t>, std::string> bytes) mutable {
                        auto current = weak.lock();
                        if (!current || current->stop_.stop_requested()) return;
                        if (!bytes.has_value() || bytes->empty()) {
                            logging::console().warn(
                                "flash", "failed to download flash image: " +
                                             (!bytes.has_value() ? bytes.error() : std::string("empty response")));
                            return;
                        }
                        const auto target =
                            std::filesystem::path(dir) / (baseName + "." + detectImageExtension(*bytes, fileName));
                        if (auto saved = writeBytesToFile(target, *bytes); saved.has_value()) {
                            logging::console().success("flash", "saved flash image: " + target.string());
                        } else {
                            logging::console().warn("flash", "failed to save flash image: " + saved.error());
                        }
                    });
            });
    }
}

std::vector<BotClientCallbacks> ClientEvents::snapshotListeners() {
    std::lock_guard lock(cbMutex);
    std::vector<BotClientCallbacks> out;
    out.reserve(listeners.size());
    for (const auto& [id, cb] : listeners) {
        (void)id;
        out.push_back(cb);
    }
    return out;
}

// Never hold the registry lock while calling user code. A listener may release
// the last BotClient. Only the current event is pinned; stop delivery immediately.
template <typename Handler, typename... Args>
void ClientEvents::notify(Handler BotClientCallbacks::* member, const Args&... args) {
    for (const auto& listener : snapshotListeners()) {
        if (stop_.stop_requested()) return;
        const auto& handler = listener.*member;
        if (handler) handler(args...);
    }
}

void ClientEvents::attach() {
    if (!directory_->session) return;
    auto weak = weak_from_this();
    session::BotSessionCallbacks callbacks;
    callbacks.onQrCode = [weak](std::vector<std::uint8_t> png, std::string url) {
        if (auto events = weak.lock()) events->notify(&BotClientCallbacks::onQrCode, png, url);
    };
    callbacks.onStateChanged = [weak](session::QrLoginState state) {
        if (auto events = weak.lock()) events->notify(&BotClientCallbacks::onStateChanged, state);
    };
    callbacks.onLoginResult = [weak](bool ok, int rc, std::string message) {
        if (auto events = weak.lock()) events->notify(&BotClientCallbacks::onLoginResult, ok, rc, message);
    };
    callbacks.onOnline = [weak] {
        auto events = weak.lock();
        if (!events) return;
        events->onlineSince = std::chrono::steady_clock::now();
        const auto& session = events->directory_->session;
        events->directory_->contacts.learnIdentity(session->uin(), session->uid());
        events->notify(&BotClientCallbacks::onOnline);
        if (events->stop_.stop_requested()) return;
        events->media_->fetchRKeys([weak](auto result) {
            if (auto current = weak.lock(); current && !current->stop_.stop_requested() && result) {
                current->media_->rememberRKeys(std::move(*result));
            }
        });
    };
    callbacks.onOffline = [weak](std::string reason, std::string title, std::string message) {
        if (auto events = weak.lock()) {
            events->onlineSince.reset();
            events->notify(&BotClientCallbacks::onOffline, reason, title, message);
        }
    };
    callbacks.onReconnect = [weak](unsigned attempt, std::chrono::milliseconds delay, std::string reason) {
        if (auto events = weak.lock()) events->notify(&BotClientCallbacks::onReconnect, attempt, delay, reason);
    };
    callbacks.onDiagnostic = [weak](std::string level, std::string message) {
        if (auto events = weak.lock()) events->notify(&BotClientCallbacks::onDiagnostic, level, message);
    };
    callbacks.onPushPacket = [weak](codec::SsoResponse packet) {
        if (auto events = weak.lock(); events && !events->stop_.stop_requested()) {
            events->handlePushPacket(std::move(packet));
        }
    };
    directory_->session->setCallbacks(std::move(callbacks));
}

void ClientEvents::handlePushPacket(codec::SsoResponse packet) {
    if (packet.command != "trpc.msg.olpush.OlPushService.MsgPush") {
        notify(&BotClientCallbacks::onOtherPushPacket, packet);
        return;
    }

    const auto& session = directory_->session;
    auto parsedPacket = protocol::parseMsgPushPacket(packet.payload, session->uin());
    if (parsedPacket.pushFlag != 0 && !parsedPacket.pushToken.empty() && session->isOnline()) {
        session->sendSsoRequest(
            makeDefaultSsoOptions(
                "trpc.msg.olpush.OlPushService.SsoPushAck",
                protocol::buildSsoPushAckRequest(parsedPacket.pushToken)),
            [](std::expected<codec::SsoResponse, msf::SsoError>) {});
    }
    auto& parsed = parsedPacket.event;
    if (!parsed.has_value()) {
        notify(&BotClientCallbacks::onDiagnostic, std::string("warn"),
               "MsgPush dropped: " + parsed.error());
        return;
    }

    if (auto* msg = std::get_if<protocol::BotMessage>(&*parsed)) {
        enrichMessage(directory_->contacts, *msg);
        const bool seen = msg->sequence != 0 && msg->peerUin != 0 &&
            store_->findIdBySeq(msg->chatType, msg->peerUin, msg->sequence).has_value();
        const std::int64_t msgId = store_->record(*msg);
        if (sukiCommandEnabled_.load() && isSukiCommand(*msg)) {
            if (!seen) {
                replySuki(*msg);
            }
            return;
        }
        if (!seen) {
            saveFlashImages(*msg, msgId);
        }
        notify(&BotClientCallbacks::onMessage, *msg, msgId);
        return;
    }

    enrichEvent(directory_->contacts, *store_, *parsed);
    const bool isRequest =
        std::holds_alternative<protocol::FriendRequestNotice>(*parsed) ||
        std::holds_alternative<protocol::GroupJoinRequestNotice>(*parsed) ||
        std::holds_alternative<protocol::GroupInviteNotice>(*parsed);
    notify(isRequest ? &BotClientCallbacks::onRequest : &BotClientCallbacks::onNotice, *parsed);
}

void ClientEvents::replySuki(const protocol::BotMessage& message) {
    const auto& session = directory_->session;
    if (stop_.stop_requested() || !session->isOnline()) return;
    const auto elapsed = onlineSince
        ? std::chrono::duration_cast<std::chrono::seconds>(
              std::chrono::steady_clock::now() - *onlineSince)
        : std::chrono::seconds{0};
    std::string text = "DeepSuki QQNT ";
    text.append(kFrameworkVersion);
    text += "\n在线时长 ";
    text += formatOnlineDuration(elapsed);
    std::vector<protocol::MessageSegment> segments{
        protocol::MessageSegment::makeText(std::move(text))};
    if (message.chatType == protocol::ChatType::Group) {
        if (message.peerUin != 0) {
            sender_->sendGroupMessage(message.peerUin, std::move(segments), {});
        }
        return;
    }
    const std::uint64_t peer = message.peerUin != 0 ? message.peerUin : message.senderUin;
    if (peer != 0 && peer != session->uin()) {
        sender_->sendPrivateMessage(peer, std::move(segments), {});
    }
}

}  // namespace deepsuki::qqnt::runtime::detail
