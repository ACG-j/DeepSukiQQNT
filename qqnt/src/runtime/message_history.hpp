#pragma once

#include "deepsuki/qqnt/runtime/message_id_store.hpp"

#include <expected>
#include <memory>
#include <span>

namespace deepsuki::qqnt::runtime::detail {

class ContactDirectory;

class MessageHistory {
public:
    MessageHistory(std::shared_ptr<ContactDirectory> directory, std::shared_ptr<MessageIdStore> store);

    void recallMessageById(
        int64_t messageId,
        std::function<void(std::expected<void, std::string>)> callback);

    void recallGroupMessage(
        uint64_t groupUin,
        uint64_t sequence,
        std::function<void(std::expected<void, std::string>)> callback);

    void recallPrivateMessage(
        uint64_t userUin,
        uint64_t sequence,
        uint32_t random,
        uint32_t timestamp,
        uint64_t clientSequence,
        std::function<void(std::expected<void, std::string>)> callback);

    void setEssenceMessage(
        uint64_t groupUin,
        uint64_t sequence,
        uint32_t random,
        bool enable,
        std::function<void(std::expected<void, std::string>)> callback);

    void getGroupHistory(
        uint64_t groupUin,
        uint64_t startSequence,
        uint64_t endSequence,
        std::function<void(std::expected<std::vector<protocol::BotMessage>, std::string>)> callback);

    void getC2CHistory(
        uint64_t userUin,
        uint64_t startSequence,
        uint64_t endSequence,
        std::function<void(std::expected<std::vector<protocol::BotMessage>, std::string>)> callback);

    void getRoamHistory(
        uint64_t userUin,
        uint32_t time,
        uint32_t count,
        std::function<void(std::expected<std::vector<protocol::BotMessage>, std::string>)> callback);

private:
    using Result = std::expected<std::vector<protocol::BotMessage>, std::string>;
    using Parser = Result (*)(std::span<const uint8_t>, uint64_t);
    void fetch(std::string command, std::vector<uint8_t> payload, Parser parser,
               std::function<void(Result)> callback);

    const std::shared_ptr<ContactDirectory> directory_;
    const std::shared_ptr<MessageIdStore> store_;
};

}  // namespace deepsuki::qqnt::runtime::detail
