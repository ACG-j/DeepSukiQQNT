module;
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

export module deepsuki.qqnt.runtime.message_id_store;
import deepsuki.qqnt.protocol.message_types;

export namespace deepsuki::qqnt::runtime {

struct MessageRecord {
    std::int64_t messageId{0};
    protocol::ChatType chatType{protocol::ChatType::Group};
    std::uint64_t peerUin{0};
    std::string peerUid;
    std::uint64_t senderUin{0};
    std::string senderUid;
    std::string senderName;
    std::uint64_t sequence{0};
    std::uint64_t clientSequence{0};
    std::uint32_t random{0};
    std::uint64_t timestamp{0};
    std::uint64_t qqMsgUid{0};
    std::vector<protocol::MessageSegment> segments;
    bool recalled{false};
};

struct SentMessageInfo {
    std::int64_t messageId{0};
    protocol::SendMessageResult protocolResult;
};

class MessageIdStore {
public:
    explicit MessageIdStore(std::size_t maxEntries = 50000);

    std::expected<void, std::string> setStateFile(std::string path);
    std::int64_t record(const protocol::BotMessage& message);
    void markRecalled(protocol::ChatType chatType, std::uint64_t peerUin, std::uint64_t sequence);
    void markRecalledById(std::int64_t messageId);
    void clear();

    struct CachedImage {
        protocol::ChatType chatType;
        std::uint64_t peerUin;
        protocol::MessageSegment segment;
    };
    struct CachedFile {
        protocol::ChatType chatType;
        std::uint64_t peerUin;
        std::string peerUid;
        std::string senderUid;
        protocol::MessageSegment segment;
    };
    [[nodiscard]] std::optional<CachedImage> findImage(std::string_view fileId) const;
    [[nodiscard]] std::optional<CachedImage> findRecord(std::string_view fileId) const;
    [[nodiscard]] std::optional<CachedImage> findVideo(std::string_view fileId) const;
    [[nodiscard]] std::optional<CachedFile> findFile(std::string_view fileId) const;
    [[nodiscard]] std::vector<MessageRecord> latestPerPeer() const;
    [[nodiscard]] std::optional<MessageRecord> findById(std::int64_t messageId) const;
    [[nodiscard]] std::optional<std::int64_t> findIdBySeq(
        protocol::ChatType chatType,
        std::uint64_t peerUin,
        std::uint64_t sequence) const;
    [[nodiscard]] std::vector<MessageRecord> recentConversations(std::size_t count) const;

private:
    struct SeqKey {
        std::uint8_t chatType{0};
        std::uint64_t peerUin{0};
        std::uint64_t sequence{0};

        bool operator==(const SeqKey& other) const noexcept = default;
    };

    struct SeqKeyHash {
        std::size_t operator()(const SeqKey& k) const noexcept;
    };

    std::size_t maxEntries_{50000};
    mutable std::mutex mutex_;
    std::int64_t nextId_{1};
    std::int64_t reservedNextId_{0};
    std::string stateFile_;
    std::deque<std::int64_t> order_;
    std::unordered_map<std::int64_t, MessageRecord> byId_;
    std::unordered_map<SeqKey, std::int64_t, SeqKeyHash> idBySeq_;

    std::expected<void, std::string> reserveLocked(std::int64_t minNext);
};

}  // namespace deepsuki::qqnt::runtime
