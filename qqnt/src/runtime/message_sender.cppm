module;
#include <atomic>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <stop_token>
#include <string>
#include <vector>

export module deepsuki.qqnt.runtime.message_sender;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.protocol.message_codec;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.contact_directory;
import deepsuki.qqnt.runtime.media_access;
import deepsuki.qqnt.runtime.message_id_store;

export namespace deepsuki::qqnt::runtime::detail {

// Owns the shared outbound sequence; contacts and history are owned jointly
// with the other runtime components. The facade requests stop on destruction.
class MessageSender : public std::enable_shared_from_this<MessageSender> {
public:
    MessageSender(
        std::shared_ptr<ContactDirectory> directory,
        std::shared_ptr<MessageIdStore> messageStore,
        std::stop_token stop,
        std::shared_ptr<MediaAccess> media = {});

    void sendGroupMessage(
        std::uint64_t groupUin,
        std::vector<protocol::MessageSegment> segments,
        std::function<void(std::expected<SentMessageInfo, std::string>)> callback);
    void sendPrivateMessage(
        std::uint64_t userUin,
        std::vector<protocol::MessageSegment> segments,
        std::function<void(std::expected<SentMessageInfo, std::string>)> callback);

private:
    using Segments = std::vector<protocol::MessageSegment>;
    using Callback = std::function<void(std::expected<SentMessageInfo, std::string>)>;
    using Target = protocol::OutboundMessageTarget;

    bool checkOnline(const Callback& callback) const;
    std::string resolveUid(std::uint64_t uin) const;
    bool fillGroupSegmentUids(std::uint64_t groupUin, Segments& segments) const;

    static std::shared_ptr<MessageSender> lockForSend(
        const std::weak_ptr<MessageSender>& weak, const Target& target, const Callback& callback);
    static void resolveCachedMediaUrls(
        const std::shared_ptr<MessageSender>& sender,
        std::shared_ptr<Segments> segments,
        std::function<void()> done);
    static void prepare(
        std::weak_ptr<MessageSender> weak, Target target, Segments segments, Callback callback);
    static void sendPrepared(
        std::weak_ptr<MessageSender> weak, Target target, Segments segments, Callback callback);
    void handleResponse(
        const Target& target,
        Segments segments,
        std::uint64_t clientSeq,
        std::uint32_t random,
        std::expected<codec::SsoResponse, msf::SsoError> response,
        const Callback& callback);

    const std::shared_ptr<ContactDirectory> directory_;
    const std::shared_ptr<MessageIdStore> messageStore_;
    const std::shared_ptr<MediaAccess> media_;
    const std::stop_token stop_;
    std::atomic<std::uint64_t> clientSequence_{1000};
};

} // namespace deepsuki::qqnt::runtime::detail
