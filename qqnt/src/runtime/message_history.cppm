module;
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

export module deepsuki.qqnt.runtime.message_history;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.contact_directory;
import deepsuki.qqnt.runtime.message_id_store;

export namespace deepsuki::qqnt::runtime::detail {

class MessageHistory {
public:
    MessageHistory(std::shared_ptr<ContactDirectory> directory, std::shared_ptr<MessageIdStore> store);

    void recallMessageById(
        std::int64_t messageId,
        std::function<void(std::expected<void, std::string>)> callback);

    void recallGroupMessage(
        std::uint64_t groupUin,
        std::uint64_t sequence,
        std::function<void(std::expected<void, std::string>)> callback);

    void recallPrivateMessage(
        std::uint64_t userUin,
        std::uint64_t sequence,
        std::uint32_t random,
        std::uint32_t timestamp,
        std::uint64_t clientSequence,
        std::function<void(std::expected<void, std::string>)> callback);

    void setEssenceMessage(
        std::uint64_t groupUin,
        std::uint64_t sequence,
        std::uint32_t random,
        bool enable,
        std::function<void(std::expected<void, std::string>)> callback);

    void markMessageReadById(
        std::int64_t messageId,
        std::function<void(std::expected<void, std::string>)> callback);

    void markGroupMessagesRead(
        std::uint64_t groupUin,
        std::uint64_t sequence,
        std::function<void(std::expected<void, std::string>)> callback);

    void markPrivateMessagesRead(
        std::uint64_t userUin,
        std::uint64_t sequence,
        std::uint64_t timestamp,
        std::function<void(std::expected<void, std::string>)> callback);

    void getGroupHistory(
        std::uint64_t groupUin,
        std::uint64_t startSequence,
        std::uint64_t endSequence,
        std::function<void(std::expected<std::vector<protocol::BotMessage>, std::string>)> callback);

    void getC2CHistory(
        std::uint64_t userUin,
        std::uint64_t startSequence,
        std::uint64_t endSequence,
        std::function<void(std::expected<std::vector<protocol::BotMessage>, std::string>)> callback);

    void getRoamHistory(
        std::uint64_t userUin,
        std::uint32_t time,
        std::uint32_t count,
        std::function<void(std::expected<std::vector<protocol::BotMessage>, std::string>)> callback);

private:
    using Result = std::expected<std::vector<protocol::BotMessage>, std::string>;
    using Parser = Result (*)(std::span<const std::uint8_t>, std::uint64_t);
    void fetch(std::string command, std::vector<std::uint8_t> payload, Parser parser,
               std::function<void(Result)> callback);

    const std::shared_ptr<ContactDirectory> directory_;
    const std::shared_ptr<MessageIdStore> store_;
};

}  // namespace deepsuki::qqnt::runtime::detail
