#pragma once

#include "deepsuki/qqnt/protocol/entities.hpp"
#include "deepsuki/qqnt/protocol/group_operations.hpp"
#include "deepsuki/qqnt/protocol/rich_media.hpp"
#include "deepsuki/qqnt/protocol/social_ops.hpp"
#include "deepsuki/qqnt/session/bot_session.hpp"

#include <mutex>

namespace deepsuki::qqnt::runtime::detail {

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
        uint64_t peerUin,
        protocol::MessageSegment segment,
        std::function<void(std::string url)> callback);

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
