#include "deepsuki/qqnt/runtime/message_id_store.hpp"

#include <utility>

namespace deepsuki::qqnt::runtime {

MessageIdStore::MessageIdStore(size_t maxEntries)
    : maxEntries_(maxEntries == 0 ? 1 : maxEntries) {}

int64_t MessageIdStore::record(const protocol::BotMessage& message) {
    std::lock_guard lock(mutex_);

    const SeqKey seqKey{
        static_cast<uint8_t>(message.chatType),
        message.peerUin,
        message.sequence,
    };
    if (message.sequence != 0 && message.peerUin != 0) {
        if (auto it = idBySeq_.find(seqKey); it != idBySeq_.end()) {
            return it->second;
        }
    }

    const int64_t id = nextId_++;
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
        const int64_t oldestId = order_.front();
        order_.pop_front();
        if (auto oldIt = byId_.find(oldestId); oldIt != byId_.end()) {
            const SeqKey oldSeq{
                static_cast<uint8_t>(oldIt->second.chatType),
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

void MessageIdStore::markRecalled(protocol::ChatType chatType, uint64_t peerUin, uint64_t sequence) {
    if (peerUin == 0 || sequence == 0) {
        return;
    }
    std::lock_guard lock(mutex_);
    const SeqKey key{static_cast<uint8_t>(chatType), peerUin, sequence};
    if (auto it = idBySeq_.find(key); it != idBySeq_.end()) {
        if (auto recIt = byId_.find(it->second); recIt != byId_.end()) {
            recIt->second.recalled = true;
        }
    }
}

void MessageIdStore::markRecalledById(int64_t messageId) {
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

std::optional<MessageRecord> MessageIdStore::findById(int64_t messageId) const {
    std::lock_guard lock(mutex_);
    if (auto it = byId_.find(messageId); it != byId_.end()) {
        return it->second;
    }
    return std::nullopt;
}

std::optional<int64_t> MessageIdStore::findIdBySeq(
    protocol::ChatType chatType,
    uint64_t peerUin,
    uint64_t sequence) const {
    if (peerUin == 0 || sequence == 0) {
        return std::nullopt;
    }
    std::lock_guard lock(mutex_);
    const SeqKey key{static_cast<uint8_t>(chatType), peerUin, sequence};
    if (auto it = idBySeq_.find(key); it != idBySeq_.end()) {
        return it->second;
    }
    return std::nullopt;
}

}  // namespace deepsuki::qqnt::runtime
