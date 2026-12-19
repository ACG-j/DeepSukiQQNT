#pragma once

#include "deepsuki/qqnt/runtime/bot_client_callbacks.hpp"
#include "deepsuki/qqnt/runtime/message_id_store.hpp"

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>

namespace deepsuki::qqnt::runtime::detail {

class ContactDirectory;
class MediaAccess;
class MessageSender;

class ClientEvents : public std::enable_shared_from_this<ClientEvents> {
public:
    ClientEvents(std::shared_ptr<ContactDirectory> directory, std::shared_ptr<MessageIdStore> store,
                 std::shared_ptr<MessageSender> sender, std::shared_ptr<MediaAccess> media,
                 std::stop_token stop);

    void attach();
    void setCallbacks(BotClientCallbacks callbacks);
    uint64_t addListener(BotClientCallbacks callbacks);
    void removeListener(uint64_t listenerId);
    void setSukiCommandEnabled(bool enabled);
    [[nodiscard]] bool sukiCommandEnabled() const noexcept;

private:
    std::vector<BotClientCallbacks> snapshotListeners();
    template <typename Handler, typename... Args>
    void notify(Handler BotClientCallbacks::* member, const Args&... args);
    void handlePushPacket(codec::SsoResponse packet);
    void replySuki(const protocol::BotMessage& message);

    const std::shared_ptr<ContactDirectory> directory_;
    const std::shared_ptr<MessageIdStore> store_;
    const std::shared_ptr<MessageSender> sender_;
    const std::shared_ptr<MediaAccess> media_;
    const std::stop_token stop_;

    std::mutex cbMutex;
    std::map<uint64_t, BotClientCallbacks> listeners;
    uint64_t nextListenerId{1};
    std::atomic<bool> sukiCommandEnabled_{true};
    std::optional<std::chrono::steady_clock::time_point> onlineSince;
};

}  // namespace deepsuki::qqnt::runtime::detail
