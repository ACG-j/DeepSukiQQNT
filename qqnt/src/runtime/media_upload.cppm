module;
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <vector>

export module deepsuki.qqnt.runtime.media_upload;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.session.bot_session;

export namespace deepsuki::qqnt::runtime::detail {

void sendMediaRequest(
    const std::shared_ptr<session::BotSession>& session,
    std::string command,
    std::vector<std::uint8_t> payload,
    std::function<void(std::expected<std::vector<std::uint8_t>, std::string>)> callback);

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

void uploadGroupFileBytes(
    const std::shared_ptr<session::BotSession>& session,
    std::uint64_t groupUin,
    std::string folderId,
    std::string fileName,
    std::vector<std::uint8_t> bytes,
    std::function<void(std::expected<std::string, std::string>)> callback);

struct PrivateFileUploadResult {
    protocol::SendMessageResult sent;
    std::string fileId;
};

void uploadPrivateFileBytes(
    const std::shared_ptr<session::BotSession>& session,
    std::uint64_t peerUin,
    std::string peerUid,
    std::string fileName,
    std::vector<std::uint8_t> bytes,
    std::function<void(std::expected<PrivateFileUploadResult, std::string>)> callback);

void uploadAvatarBytes(
    const std::shared_ptr<session::BotSession>& session,
    std::uint64_t groupUin,
    std::vector<std::uint8_t> bytes,
    std::function<void(std::expected<void, std::string>)> callback);

} // namespace deepsuki::qqnt::runtime
