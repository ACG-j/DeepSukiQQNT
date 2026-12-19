#pragma once

#include "deepsuki/qqnt/msf/sso_transport.hpp"
#include "deepsuki/qqnt/protocol/message_codec.hpp"
#include "deepsuki/qqnt/runtime/message_id_store.hpp"

#include <atomic>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <stop_token>
#include <string>
#include <vector>

namespace deepsuki::qqnt::runtime::detail {

class ContactDirectory;

// Owns the shared outbound sequence; contacts and history are owned jointly
// with the other runtime components. The facade requests stop on destruction.
class MessageSender : public std::enable_shared_from_this<MessageSender> {
public:
    MessageSender(
        std::shared_ptr<ContactDirectory> directory,
        std::shared_ptr<MessageIdStore> messageStore,
        std::stop_token stop);

    void sendGroupMessage(
        uint64_t groupUin,
        std::vector<protocol::MessageSegment> segments,
        std::function<void(std::expected<SentMessageInfo, std::string>)> callback);
    void sendPrivateMessage(
        uint64_t userUin,
        std::vector<protocol::MessageSegment> segments,
        std::function<void(std::expected<SentMessageInfo, std::string>)> callback);

private:
    using Segments = std::vector<protocol::MessageSegment>;
    using Callback = std::function<void(std::expected<SentMessageInfo, std::string>)>;
    using Target = protocol::OutboundMessageTarget;

    bool checkOnline(const Callback& callback) const;
    std::string resolveUid(uint64_t uin) const;
    bool fillGroupSegmentUids(uint64_t groupUin, Segments& segments) const;

    static std::shared_ptr<MessageSender> lockForSend(
        const std::weak_ptr<MessageSender>& weak, const Target& target, const Callback& callback);
    static void prepare(
        std::weak_ptr<MessageSender> weak, Target target, Segments segments, Callback callback);
    static void sendPrepared(
        std::weak_ptr<MessageSender> weak, Target target, Segments segments, Callback callback);
    void handleResponse(
        const Target& target,
        Segments segments,
        uint64_t clientSeq,
        uint32_t random,
        std::expected<codec::SsoResponse, msf::SsoError> response,
        const Callback& callback);

    const std::shared_ptr<ContactDirectory> directory_;
    const std::shared_ptr<MessageIdStore> messageStore_;
    const std::stop_token stop_;
    std::atomic<uint64_t> clientSequence_{1000};
};

} // namespace deepsuki::qqnt::runtime::detail
