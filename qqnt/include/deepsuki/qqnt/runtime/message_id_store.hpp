#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

import deepsuki.qqnt.protocol.message_types;

namespace deepsuki::qqnt::runtime {

struct MessageRecord {
    int64_t messageId{0};
    protocol::ChatType chatType{protocol::ChatType::Group};
    uint64_t peerUin{0};
    std::string peerUid;
    uint64_t senderUin{0};
    std::string senderUid;
    std::string senderName;
    uint64_t sequence{0};
    uint64_t clientSequence{0};
    uint32_t random{0};
    uint64_t timestamp{0};
    uint64_t qqMsgUid{0};
    std::vector<protocol::MessageSegment> segments;
    bool recalled{false};
};

struct SentMessageInfo {
    int64_t messageId{0};
    protocol::SendMessageResult protocolResult;
};

class MessageIdStore {
public:
    explicit MessageIdStore(size_t maxEntries = 50000);

    int64_t record(const protocol::BotMessage& message);
    void markRecalled(protocol::ChatType chatType, uint64_t peerUin, uint64_t sequence);
    void markRecalledById(int64_t messageId);
    void clear();

    struct CachedImage {
        protocol::ChatType chatType;
        uint64_t peerUin;
        protocol::MessageSegment segment;
    };
    [[nodiscard]] std::optional<CachedImage> findImage(std::string_view fileId) const;
    [[nodiscard]] std::optional<MessageRecord> findById(int64_t messageId) const;
    [[nodiscard]] std::optional<int64_t> findIdBySeq(
        protocol::ChatType chatType,
        uint64_t peerUin,
        uint64_t sequence) const;

private:
    struct SeqKey {
        uint8_t chatType{0};
        uint64_t peerUin{0};
        uint64_t sequence{0};

        bool operator==(const SeqKey& other) const noexcept = default;
    };

    struct SeqKeyHash {
        size_t operator()(const SeqKey& k) const noexcept {
            const size_t h1 = std::hash<uint64_t>{}(k.peerUin);
            const size_t h2 = std::hash<uint64_t>{}(k.sequence);
            return h1 ^ (h2 + 0x9e3779b97f4a7c15ULL + (h1 << 6) + (h1 >> 2) + k.chatType);
        }
    };

    size_t maxEntries_{50000};
    mutable std::mutex mutex_;
    int64_t nextId_{1};
    std::deque<int64_t> order_;
    std::unordered_map<int64_t, MessageRecord> byId_;
    std::unordered_map<SeqKey, int64_t, SeqKeyHash> idBySeq_;
};

}  // namespace deepsuki::qqnt::runtime
