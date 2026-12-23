module;
#include <atomic>
#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <vector>

export module deepsuki.qqnt.runtime.client_events;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.bot_client_callbacks;
import deepsuki.qqnt.runtime.contact_directory;
import deepsuki.qqnt.runtime.media_access;
import deepsuki.qqnt.runtime.message_id_store;
import deepsuki.qqnt.runtime.message_sender;

export namespace deepsuki::qqnt::runtime::detail {

class ClientEvents : public std::enable_shared_from_this<ClientEvents> {
public:
    ClientEvents(std::shared_ptr<ContactDirectory> directory, std::shared_ptr<MessageIdStore> store,
                 std::shared_ptr<MessageSender> sender, std::shared_ptr<MediaAccess> media,
                 std::stop_token stop);

    void attach();
    void setCallbacks(BotClientCallbacks callbacks);
    std::uint64_t addListener(BotClientCallbacks callbacks);
    void removeListener(std::uint64_t listenerId);
    void setSukiCommandEnabled(bool enabled);
    [[nodiscard]] bool sukiCommandEnabled() const noexcept;
    void setFlashSaveDir(std::string dir);
    [[nodiscard]] std::string flashSaveDir() const;

private:
    std::vector<BotClientCallbacks> snapshotListeners();
    template <typename Handler, typename... Args>
    void notify(Handler BotClientCallbacks::* member, const Args&... args);
    void handlePushPacket(codec::SsoResponse packet);
    void saveFlashImages(const protocol::BotMessage& message, std::int64_t messageId);
    void replySuki(const protocol::BotMessage& message);

    const std::shared_ptr<ContactDirectory> directory_;
    const std::shared_ptr<MessageIdStore> store_;
    const std::shared_ptr<MessageSender> sender_;
    const std::shared_ptr<MediaAccess> media_;
    const std::stop_token stop_;

    std::mutex cbMutex;
    std::map<std::uint64_t, BotClientCallbacks> listeners;
    std::uint64_t nextListenerId{1};
    std::atomic<bool> sukiCommandEnabled_{true};
    mutable std::mutex flashSaveMutex_;
    std::string flashSaveDir_;
    std::optional<std::chrono::steady_clock::time_point> onlineSince;
};

}  // namespace deepsuki::qqnt::runtime::detail
