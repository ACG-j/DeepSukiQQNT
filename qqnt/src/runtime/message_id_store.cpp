module deepsuki.qqnt.runtime.message_id_store;
import std;
import deepsuki.qqnt.protocol.message_types;

namespace deepsuki::qqnt::runtime {

namespace {

constexpr std::int64_t kReserveBlock = 1024;
constexpr std::int64_t kIdSeedEpoch = 1700000000LL;

std::int64_t initialSeedId() {
    const auto now = std::chrono::duration_cast<std::chrono::seconds>(
                         std::chrono::system_clock::now().time_since_epoch())
                         .count();
    return std::max<std::int64_t>(1, now - kIdSeedEpoch);
}

}  // namespace

std::size_t MessageIdStore::SeqKeyHash::operator()(const SeqKey& k) const noexcept {
    const std::size_t h1 = std::hash<std::uint64_t>{}(k.peerUin);
    const std::size_t h2 = std::hash<std::uint64_t>{}(k.sequence);
    return h1 ^ (h2 + 0x9e3779b97f4a7c15ULL + (h1 << 6) + (h1 >> 2) + k.chatType);
}

MessageIdStore::MessageIdStore(std::size_t maxEntries)
    : maxEntries_(maxEntries == 0 ? 1 : maxEntries) {}

std::expected<void, std::string> MessageIdStore::reserveLocked(std::int64_t minNext) {
    const std::int64_t target = minNext + kReserveBlock;
    const std::filesystem::path statePath(stateFile_);
    if (const auto parent = statePath.parent_path(); !parent.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(parent, ec);
        if (ec) {
            return std::unexpected("failed to create message id state directory: " + ec.message());
        }
    }
    const std::filesystem::path tmpPath = stateFile_ + ".tmp";
    {
        std::ofstream out(tmpPath, std::ios::trunc);
        if (!out) {
            return std::unexpected("failed to open message id state temp file: " + tmpPath.string());
        }
        out << target << '\n';
        out.flush();
        if (!out) {
            return std::unexpected("failed to write message id state temp file: " + tmpPath.string());
        }
    }
    std::error_code ec;
    std::filesystem::rename(tmpPath, statePath, ec);
    if (ec) {
        std::filesystem::remove(tmpPath, ec);
        return std::unexpected("failed to replace message id state file: " + statePath.string());
    }
    reservedNextId_ = target;
    return {};
}

std::expected<void, std::string> MessageIdStore::setStateFile(std::string path) {
    std::lock_guard lock(mutex_);
    if (path.empty()) {
        stateFile_.clear();
        reservedNextId_ = 0;
        return {};
    }
    std::int64_t loaded = 0;
    {
        std::ifstream in(path);
        if (in) {
            std::int64_t value = 0;
            if (in >> value && value > 0) {
                loaded = value;
            }
        }
    }
    const std::int64_t floorId = loaded > 0 ? loaded : initialSeedId();
    nextId_ = std::max(nextId_, floorId);
    stateFile_ = std::move(path);
    return reserveLocked(nextId_);
}

std::int64_t MessageIdStore::record(const protocol::BotMessage& message) {
    std::lock_guard lock(mutex_);

    const SeqKey seqKey{
        static_cast<std::uint8_t>(message.chatType),
        message.peerUin,
        message.sequence,
    };
    if (message.sequence != 0 && message.peerUin != 0) {
        if (auto it = idBySeq_.find(seqKey); it != idBySeq_.end()) {
            return it->second;
        }
    }

    if (!stateFile_.empty() && nextId_ >= reservedNextId_) {
        (void)reserveLocked(nextId_);
    }
    const std::int64_t id = nextId_++;
    MessageRecord rec;
    rec.messageId = id;
    rec.chatType = message.chatType;
    rec.peerUin = message.peerUin;
    rec.peerUid = message.peerUid;
    rec.senderUin = message.senderUin;
    rec.senderUid = message.senderUid;
    rec.senderName = message.senderName;
    rec.sequence = message.sequence;
    rec.clientSequence = message.clientSequence;
    rec.random = message.random;
    rec.timestamp = message.timestamp;
    rec.qqMsgUid = message.messageUid;
    rec.segments = message.segments;

    byId_.emplace(id, std::move(rec));
    order_.push_back(id);
    if (message.sequence != 0 && message.peerUin != 0) {
        idBySeq_[seqKey] = id;
    }

    while (order_.size() > maxEntries_) {
        const std::int64_t oldestId = order_.front();
        order_.pop_front();
        if (auto oldIt = byId_.find(oldestId); oldIt != byId_.end()) {
            const SeqKey oldSeq{
                static_cast<std::uint8_t>(oldIt->second.chatType),
                oldIt->second.peerUin,
                oldIt->second.sequence,
            };
            if (auto sIt = idBySeq_.find(oldSeq); sIt != idBySeq_.end() && sIt->second == oldestId) {
                idBySeq_.erase(sIt);
            }
            byId_.erase(oldIt);
        }
    }
    return id;
}

void MessageIdStore::markRecalled(protocol::ChatType chatType, std::uint64_t peerUin, std::uint64_t sequence) {
    if (peerUin == 0 || sequence == 0) {
        return;
    }
    std::lock_guard lock(mutex_);
    const SeqKey key{static_cast<std::uint8_t>(chatType), peerUin, sequence};
    if (auto it = idBySeq_.find(key); it != idBySeq_.end()) {
        if (auto recIt = byId_.find(it->second); recIt != byId_.end()) {
            recIt->second.recalled = true;
        }
    }
}

void MessageIdStore::markRecalledById(std::int64_t messageId) {
    std::lock_guard lock(mutex_);
    if (auto it = byId_.find(messageId); it != byId_.end()) {
        it->second.recalled = true;
    }
}

void MessageIdStore::clear() {
    std::lock_guard lock(mutex_);
    order_.clear();
    byId_.clear();
    idBySeq_.clear();
}

std::optional<MessageIdStore::CachedImage> MessageIdStore::findImage(std::string_view fileId) const {
    std::lock_guard lock(mutex_);
    // Prefer the newest occurrence when the same image has been forwarded.
    for (auto it = order_.rbegin(); it != order_.rend(); ++it) {
        const auto& record = byId_.at(*it);
        if (record.recalled) continue;
        for (const auto& segment : record.segments) {
            if (segment.kind == protocol::SegmentKind::Image && segment.fileId == fileId) {
                return CachedImage{record.chatType, record.peerUin, segment};
            }
        }
    }
    return std::nullopt;
}

std::optional<MessageIdStore::CachedImage> MessageIdStore::findRecord(std::string_view fileId) const {
    std::lock_guard lock(mutex_);
    for (auto it = order_.rbegin(); it != order_.rend(); ++it) {
        const auto& record = byId_.at(*it);
        if (record.recalled) continue;
        for (const auto& segment : record.segments) {
            if (segment.kind == protocol::SegmentKind::Record && segment.fileId == fileId) {
                return CachedImage{record.chatType, record.peerUin, segment};
            }
        }
    }
    return std::nullopt;
}

std::optional<MessageIdStore::CachedImage> MessageIdStore::findVideo(std::string_view fileId) const {
    if (fileId.empty()) return std::nullopt;
    std::lock_guard lock(mutex_);
    for (auto it = order_.rbegin(); it != order_.rend(); ++it) {
        const auto& record = byId_.at(*it);
        if (record.recalled) continue;
        for (const auto& segment : record.segments) {
            if (segment.kind == protocol::SegmentKind::Video && segment.fileId == fileId) {
                return CachedImage{record.chatType, record.peerUin, segment};
            }
        }
    }
    return std::nullopt;
}

std::optional<MessageIdStore::CachedFile> MessageIdStore::findFile(std::string_view fileId) const {
    if (fileId.empty()) return std::nullopt;
    std::lock_guard lock(mutex_);
    for (auto it = order_.rbegin(); it != order_.rend(); ++it) {
        const auto& record = byId_.at(*it);
        if (record.recalled) continue;
        for (const auto& segment : record.segments) {
            if (segment.kind == protocol::SegmentKind::File && segment.fileId == fileId) {
                return CachedFile{record.chatType, record.peerUin, record.peerUid, record.senderUid, segment};
            }
        }
    }
    return std::nullopt;
}

std::vector<MessageRecord> MessageIdStore::latestPerPeer() const {
    std::lock_guard lock(mutex_);
    std::vector<MessageRecord> out;
    std::set<std::pair<protocol::ChatType, std::uint64_t>> seen;
    for (auto it = order_.rbegin(); it != order_.rend(); ++it) {
        const auto& rec = byId_.at(*it);
        if (rec.recalled || rec.peerUin == 0 || rec.sequence == 0) continue;
        if (seen.emplace(rec.chatType, rec.peerUin).second) {
            out.push_back(rec);
        }
    }
    return out;
}

std::optional<MessageRecord> MessageIdStore::findById(std::int64_t messageId) const {
    std::lock_guard lock(mutex_);
    if (auto it = byId_.find(messageId); it != byId_.end()) {
        return it->second;
    }
    return std::nullopt;
}

std::optional<std::int64_t> MessageIdStore::findIdBySeq(
    protocol::ChatType chatType,
    std::uint64_t peerUin,
    std::uint64_t sequence) const {
    if (peerUin == 0 || sequence == 0) {
        return std::nullopt;
    }
    std::lock_guard lock(mutex_);
    const SeqKey key{static_cast<std::uint8_t>(chatType), peerUin, sequence};
    if (auto it = idBySeq_.find(key); it != idBySeq_.end()) {
        return it->second;
    }
    return std::nullopt;
}

std::vector<MessageRecord> MessageIdStore::recentConversations(std::size_t count) const {
    std::vector<MessageRecord> out;
    if (count == 0) return out;
    std::lock_guard lock(mutex_);
    std::unordered_set<std::uint64_t> seen;
    out.reserve(std::min<std::size_t>(count, 64));
    for (auto it = order_.rbegin(); it != order_.rend() && out.size() < count; ++it) {
        const auto recIt = byId_.find(*it);
        if (recIt == byId_.end() || recIt->second.peerUin == 0) continue;
        const auto& rec = recIt->second;
        const std::uint64_t key =
            (static_cast<std::uint64_t>(rec.chatType) << 62U) ^ rec.peerUin;
        if (!seen.insert(key).second) continue;
        out.push_back(rec);
    }
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
        return a.timestamp != b.timestamp ? a.timestamp > b.timestamp : a.messageId > b.messageId;
    });
    return out;
}

}  // namespace deepsuki::qqnt::runtime
