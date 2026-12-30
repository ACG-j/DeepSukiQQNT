module;
#include <array>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

export module deepsuki.qqnt.runtime.media_upload;
import deepsuki.qqnt.protocol.highway_session;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.session.bot_session;

export namespace deepsuki::qqnt::runtime::detail {

[[nodiscard]] std::string selectMediaRef(const protocol::MessageSegment& segment);

void sendMediaRequest(
    const std::shared_ptr<session::BotSession>& session,
    std::string command,
    std::vector<std::uint8_t> payload,
    std::function<void(std::expected<std::vector<std::uint8_t>, std::string>)> callback);

void withHighwaySession(
    const std::shared_ptr<session::BotSession>& session,
    std::function<void(std::expected<protocol::HighwaySessionResult, std::string>)> callback);

void putHighway(
    const std::shared_ptr<session::BotSession>& session,
    const protocol::HighwaySessionResult& ticket,
    std::uint32_t commandId,
    std::vector<std::uint8_t> ext,
    std::vector<std::uint8_t> file,
    const std::vector<std::string>& fallbackUrls,
    std::function<void(std::expected<void, std::string>)> callback);

void putHighwayFile(
    const std::shared_ptr<session::BotSession>& session,
    const protocol::HighwaySessionResult& ticket,
    std::uint32_t commandId,
    std::vector<std::uint8_t> ext,
    std::filesystem::path filePath,
    std::uint64_t fileSize,
    std::array<std::uint8_t, 16> fileMd5,
    const std::vector<std::string>& fallbackUrls,
    std::function<void(std::expected<void, std::string>)> callback);

// The caller keeps segment alive through completion.
void uploadRich(
    const std::shared_ptr<session::BotSession>& session,
    bool isGroup,
    std::uint64_t peerUin,
    const std::string& peerUid,
    protocol::MessageSegment& segment,
    std::function<void(std::expected<void, std::string>)> callback);

} // namespace deepsuki::qqnt::runtime::detail

export namespace deepsuki::qqnt::runtime {

void uploadAvatarBytes(
    const std::shared_ptr<session::BotSession>& session,
    std::uint64_t groupUin,
    std::vector<std::uint8_t> bytes,
    std::function<void(std::expected<void, std::string>)> callback);

} // namespace deepsuki::qqnt::runtime
