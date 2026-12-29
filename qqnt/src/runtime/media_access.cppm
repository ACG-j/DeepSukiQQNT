module;
#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

export module deepsuki.qqnt.runtime.media_access;
import deepsuki.qqnt.protocol.account_ext;
import deepsuki.qqnt.protocol.highway_session;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.rich_media;
import deepsuki.qqnt.protocol.social_ops;
import deepsuki.qqnt.session.bot_session;

export namespace deepsuki::qqnt::runtime::detail {

class MediaAccess {
public:
    explicit MediaAccess(std::shared_ptr<session::BotSession> session);

    void fetchRKeys(
        std::function<void(std::expected<std::vector<protocol::RKeyEntry>, std::string>)> callback);

    void rememberRKeys(std::vector<protocol::RKeyEntry> keys);
    [[nodiscard]] bool hasFreshRKeys() const;
    [[nodiscard]] std::string imageDownloadUrl(std::string_view fileId, bool isGroup) const;
    void resolveImageDownloadUrl(
        bool isGroup,
        std::uint64_t peerUin,
        protocol::MessageSegment segment,
        std::function<void(std::string url)> callback);
    void resolveRecordDownloadUrl(
        bool isGroup,
        std::uint64_t peerUin,
        protocol::MessageSegment segment,
        std::function<void(std::string url)> callback);
    void resolveVideoDownloadUrl(
        bool isGroup,
        std::uint64_t peerUin,
        protocol::MessageSegment segment,
        std::function<void(std::string url)> callback);
    void resolveFileDownloadUrl(
        std::string fileId,
        std::string fileHash,
        std::string fileName,
        std::function<void(std::string url)> callback);
    void downloadMediaUrl(
        std::string url,
        std::function<void(std::expected<std::vector<std::uint8_t>, std::string>)> callback);

    void requestPttTrans(
        const protocol::PttTransRequest& req,
        std::function<void(std::expected<protocol::PttTransResult, std::string>)> callback);

    void ocrImage(
        std::string imageUrl,
        std::function<void(std::expected<protocol::OcrResult, std::string>)> callback);

    void fetchHighwaySession(
        std::function<void(std::expected<protocol::HighwaySessionResult, std::string>)> callback);

private:
    const std::shared_ptr<session::BotSession> session;
    mutable std::mutex rkeyMutex;
    std::string groupRKey;
    std::string privateRKey;
    std::chrono::steady_clock::time_point rkeyFetched{};
    std::chrono::seconds rkeyTtl{0};
};

}  // namespace deepsuki::qqnt::runtime::detail
