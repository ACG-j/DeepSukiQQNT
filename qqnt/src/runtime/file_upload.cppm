module;
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <vector>

export module deepsuki.qqnt.runtime.file_upload;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.session.bot_session;

export namespace deepsuki::qqnt::runtime {

struct GroupFileUploadResult {
    std::string fileId;
    std::string fileName;
    std::uint64_t fileSize{0};
    std::uint32_t busId{102};
};

void uploadGroupFileBytes(
    const std::shared_ptr<session::BotSession>& session,
    std::uint64_t groupUin,
    std::string folderId,
    std::string fileName,
    std::vector<std::uint8_t> bytes,
    std::function<void(std::expected<std::string, std::string>)> callback,
    std::uint32_t busId = 0);

// Streams local files directly from disk (up to 4 GiB) or loads remote/base64 URIs.
// Automatically retries permanent 0x6d6_0 (busId=102) rejection once with temporary busId=104.
void uploadGroupFileRef(
    const std::shared_ptr<session::BotSession>& session,
    std::uint64_t groupUin,
    std::string folderId,
    std::string ref,
    std::string explicitFileName,
    std::function<void(std::expected<GroupFileUploadResult, std::string>)> callback,
    std::uint32_t busId = 0);

struct PrivateFileUploadResult {
    protocol::SendMessageResult sent;
    std::string fileId;
    std::string fileName;
    std::uint64_t fileSize{0};
    std::string fileHash;
};

void uploadPrivateFileBytes(
    const std::shared_ptr<session::BotSession>& session,
    std::uint64_t peerUin,
    std::string peerUid,
    std::string fileName,
    std::vector<std::uint8_t> bytes,
    std::function<void(std::expected<PrivateFileUploadResult, std::string>)> callback);

// Streams local files directly from disk (up to 4 GiB) or loads remote/base64 URIs.
void uploadPrivateFileRef(
    const std::shared_ptr<session::BotSession>& session,
    std::uint64_t peerUin,
    std::string peerUid,
    std::string ref,
    std::string explicitFileName,
    std::function<void(std::expected<PrivateFileUploadResult, std::string>)> callback);

} // namespace deepsuki::qqnt::runtime
