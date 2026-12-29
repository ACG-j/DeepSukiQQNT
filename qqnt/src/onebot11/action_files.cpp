module;
#include <cstdint>

module deepsuki.qqnt.onebot11.action_files;
import std;
import nlohmann.json;
import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.net.async_http;
import deepsuki.qqnt.net.resource_loader;
import deepsuki.qqnt.onebot11.action_params;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.protocol.group_fs;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.media_pipeline;
import deepsuki.qqnt.runtime.media_upload;
import deepsuki.qqnt.runtime.message_id_store;
import deepsuki.qqnt.runtime.outbound_types;
import deepsuki.qqnt.session.bot_session;

namespace deepsuki::qqnt::onebot11 {

void uploadFile(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    const uint64_t userId = getJsonU64(params, "user_id");
    protocol::MessageSegment seg;
    seg.kind = protocol::SegmentKind::File;
    seg.fileId = getJsonString(params, "file");
    seg.fileName = getJsonString(params, "name");
    const bool isGroup = action == "upload_group_file";
    if (seg.fileId.empty() || (isGroup ? groupId == 0 : userId == 0)) {
        finish(errResp(10002, "Missing file path or target id"));
        return;
    }
    if (isGroup && client.session()) {
        std::string folder = getJsonString(params, "folder");
        if (folder.empty()) folder = getJsonString(params, "folder_id");
        if (!folder.empty()) {
            const std::string ref = seg.fileId;
            const std::string explicitName = seg.fileName;
            net::loadResource(client.session()->eventLoop(), ref,
                              [session = client.session(), groupId, folder, ref, explicitName,
                               finish = std::move(finish)](auto bytes) mutable {
                                  if (!bytes.has_value()) {
                                      finish(errResp(10003, bytes.error()));
                                      return;
                                  }
                                  const auto name = explicitName.empty() ? net::resourceBaseName(ref) : explicitName;
                                  runtime::uploadGroupFileBytes(
                                      session, groupId, folder, name, std::move(*bytes),
                                      [finish = std::move(finish)](auto id) {
                                          if (!id.has_value()) {
                                              finish(errResp(10003, id.error()));
                                              return;
                                          }
                                          finish(okResp({{"file_id", *id}}));
                                      });
                              }, client.session()->httpProxy());
            return;
        }
    }
    auto runUpload = [&client, isGroup, groupId, userId, seg, finish = std::move(finish)](std::string peerUid) mutable {
        runtime::prepareOutboundSegments(
            client.session(),
            isGroup ? protocol::ChatType::Group : protocol::ChatType::Private,
            isGroup ? groupId : userId,
            peerUid,
            {seg},
            {},
            [&client, isGroup, userId, peerUid, finish = std::move(finish)](auto prepared) mutable {
                if (!prepared.has_value()) { finish(errResp(10003, prepared.error())); return; }
                std::string fileId;
                if (!prepared->segments.empty()) fileId = prepared->segments.front().fileId;
                if (!isGroup && !fileId.empty()) {
                    protocol::BotMessage msg;
                    msg.chatType = protocol::ChatType::Private;
                    msg.peerUin = userId;
                    msg.peerUid = peerUid;
                    if (client.session()) {
                        msg.senderUin = client.session()->uin();
                        msg.senderUid = client.session()->uid();
                    }
                    msg.isOutgoing = true;
                    msg.timestamp = static_cast<std::uint64_t>(std::time(nullptr));
                    if (prepared->alreadySent.has_value()) {
                        msg.sequence = prepared->alreadySent->sequence;
                    }
                    msg.segments = prepared->segments;
                    client.messageStore().record(msg);
                }
                finish(okResp({{"file_id", fileId}}));
            });
    };
    const std::string cachedUid = isGroup ? std::string{} : client.contacts().resolveUid(userId);
    if (!isGroup && cachedUid.empty()) {
        client.fetchFriends(true, [&client, userId, runUpload = std::move(runUpload)](auto) mutable {
            runUpload(client.contacts().resolveUid(userId));
        });
        return;
    }
    runUpload(cachedUid);
}

void getGroupFiles(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    if (groupId == 0 || !client.session()) { finish(errResp(10002, "Missing 'group_id'")); return; }
    msf::SsoRequestOptions opts;
    opts.command = "OidbSvcTrpcTcp.0x6d8_1";
    opts.payload = protocol::buildGroupFileListOidb(
        groupId,
        getJsonString(params, "folder_id"),
        static_cast<uint32_t>(getJsonU64(params, "start")),
        static_cast<uint32_t>(getJsonU64(params, "count")));
    opts.protocol = codec::ServiceProtocol::Protocol12;
    opts.encrypt = codec::EncryptType::D2Key;
    opts.signIfWhitelisted = true;
    client.session()->sendSsoRequest(std::move(opts), [groupId, finish = std::move(finish)](auto resp) {
        if (!resp.has_value() || resp->retcode != 0) {
            finish(errResp(10003, resp.has_value() ? "group file list failed" : resp.error().message));
            return;
        }
        auto parsed = protocol::parseGroupFileListOidb(resp->payload);
        if (!parsed.has_value()) { finish(errResp(10003, parsed.error())); return; }
        auto toFileJson = [groupId](const protocol::GroupFsEntry& entry) {
            return nlohmann::json{
                {"group_id", groupId},
                {"file_id", entry.id},
                {"file_name", entry.name},
                {"file_size", entry.size},
                {"busid", entry.busId},
                {"id", entry.id},
                {"parent_id", entry.parentId},
                {"name", entry.name},
                {"size", entry.size},
                {"uploader", entry.uploaderUin},
                {"upload_time", entry.uploadTime},
                {"modify_time", entry.modifyTime},
                {"download_times", entry.downloadTimes},
                {"is_folder", entry.folder},
            };
        };
        auto toFolderJson = [groupId](const protocol::GroupFsEntry& entry) {
            return nlohmann::json{
                {"group_id", groupId},
                {"folder_id", entry.id},
                {"folder_name", entry.name},
                {"id", entry.id},
                {"parent_id", entry.parentId},
                {"name", entry.name},
                {"size", entry.size},
                {"busid", entry.busId},
                {"uploader", entry.uploaderUin},
                {"upload_time", entry.uploadTime},
                {"modify_time", entry.modifyTime},
                {"download_times", entry.downloadTimes},
                {"is_folder", entry.folder},
            };
        };
        nlohmann::json files = nlohmann::json::array();
        nlohmann::json folders = nlohmann::json::array();
        for (const auto& file : parsed->files) files.push_back(toFileJson(file));
        for (const auto& folder : parsed->folders) folders.push_back(toFolderJson(folder));
        finish(okResp({{"files", std::move(files)}, {"folders", std::move(folders)}, {"end", parsed->end}}));
    });
}

void getGroupFileSystemInfo(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    if (groupId == 0 || !client.session()) {
        finish(errResp(10002, "Missing 'group_id'"));
        return;
    }
    msf::SsoRequestOptions countOpts;
    countOpts.command = "OidbSvcTrpcTcp.0x6d8_2";
    countOpts.payload = protocol::buildGroupFileCountOidb(groupId);
    countOpts.protocol = codec::ServiceProtocol::Protocol12;
    countOpts.encrypt = codec::EncryptType::D2Key;
    countOpts.signIfWhitelisted = true;
    auto session = client.session();
    session->sendSsoRequest(
        std::move(countOpts),
        [session, groupId, finish = std::move(finish)](auto countResp) mutable {
            if (!countResp.has_value() || countResp->retcode != 0) {
                finish(errResp(10003, countResp.has_value() ? "group file count failed" : countResp.error().message));
                return;
            }
            auto count = protocol::parseGroupFileCountOidb(countResp->payload);
            if (!count.has_value()) {
                finish(errResp(10003, count.error()));
                return;
            }
            msf::SsoRequestOptions spaceOpts;
            spaceOpts.command = "OidbSvcTrpcTcp.0x6d8_3";
            spaceOpts.payload = protocol::buildGroupFileSpaceOidb(groupId);
            spaceOpts.protocol = codec::ServiceProtocol::Protocol12;
            spaceOpts.encrypt = codec::EncryptType::D2Key;
            spaceOpts.signIfWhitelisted = true;
            session->sendSsoRequest(
                std::move(spaceOpts),
                [count = *count, finish = std::move(finish)](auto spaceResp) mutable {
                    if (!spaceResp.has_value() || spaceResp->retcode != 0) {
                        finish(errResp(10003, spaceResp.has_value() ? "group file space failed" : spaceResp.error().message));
                        return;
                    }
                    auto space = protocol::parseGroupFileSpaceOidb(spaceResp->payload);
                    if (!space.has_value()) {
                        finish(errResp(10003, space.error()));
                        return;
                    }
                    finish(okResp({
                        {"file_count", count.fileCount},
                        {"limit_count", count.limitCount},
                        {"used_space", space->usedSpace},
                        {"total_space", space->totalSpace},
                    }));
                });
        });
}

void getGroupFileUrl(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    const std::string fileId = getJsonString(params, "file_id");
    const std::string fileName = getJsonString(params, "name");
    const uint32_t busId = static_cast<uint32_t>(getJsonU64(params, "busid"));
    if (groupId == 0 || fileId.empty() || !client.session()) {
        finish(errResp(10002, "Missing 'group_id' or 'file_id'"));
        return;
    }
    msf::SsoRequestOptions opts;
    opts.command = "OidbSvcTrpcTcp.0x6d6_2";
    opts.payload = protocol::buildGroupFileDownloadOidb(groupId, fileId, busId);
    opts.protocol = codec::ServiceProtocol::Protocol12;
    opts.encrypt = codec::EncryptType::D2Key;
    opts.signIfWhitelisted = true;
    client.session()->sendSsoRequest(std::move(opts), [finish = std::move(finish), fileName](auto resp) {
        if (!resp.has_value() || resp->retcode != 0) {
            finish(errResp(10003, resp.has_value() ? "group file url failed" : resp.error().message));
            return;
        }
        auto parsed = protocol::parseGroupFileDownloadOidb(resp->payload, fileName);
        if (!parsed.has_value()) { finish(errResp(10003, parsed.error())); return; }
        finish(okResp({{"url", *parsed}}));
    });
}

void getPrivateFileUrl(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    std::string fileId = getJsonString(params, "file_id");
    if (fileId.empty()) fileId = getJsonString(params, "file");
    std::string fileHash = getJsonString(params, "file_hash");
    std::string fileName = getJsonString(params, "name");
    if (fileId.empty() || !client.session()) {
        finish(errResp(10002, "Missing 'file_id'"));
        return;
    }
    std::string receiverUid = client.session()->uid();
    if (auto cached = client.messageStore().findFile(fileId);
        cached.has_value() && cached->chatType != protocol::ChatType::Group) {
        if (fileHash.empty()) fileHash = cached->segment.fileHash;
        if (fileName.empty()) fileName = cached->segment.fileName;
        if (!cached->peerUid.empty() && cached->senderUid == client.session()->uid()) {
            receiverUid = cached->peerUid;
        }
    }
    msf::SsoRequestOptions opts;
    opts.command = "OidbSvcTrpcTcp.0xe37_1200";
    opts.payload = protocol::buildOfflineFileDownloadOidb(receiverUid, fileId, fileHash);
    opts.protocol = codec::ServiceProtocol::Protocol12;
    opts.encrypt = codec::EncryptType::D2Key;
    opts.signIfWhitelisted = true;
    client.session()->sendSsoRequest(std::move(opts), [finish = std::move(finish), fileName](auto resp) {
        if (!resp.has_value() || resp->retcode != 0) {
            finish(errResp(10003, resp.has_value() ? "private file url failed" : resp.error().message));
            return;
        }
        auto parsed = protocol::parseOfflineFileDownloadOidb(resp->payload, fileName);
        if (!parsed.has_value()) { finish(errResp(10003, parsed.error())); return; }
        finish(okResp({
            {"url", parsed->url},
            {"file", parsed->url},
            {"file_name", parsed->fileName},
            {"file_size", parsed->fileSize},
        }));
    });
}

void getFile(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    if (getJsonU64(params, "group_id") != 0) {
        return getGroupFileUrl(client, params, std::move(finish));
    }
    std::string fileId = getJsonString(params, "file_id");
    if (fileId.empty()) fileId = getJsonString(params, "file");
    if (!fileId.empty()) {
        if (auto cached = client.messageStore().findFile(fileId);
            cached.has_value() && cached->chatType == protocol::ChatType::Group && cached->peerUin != 0) {
            nlohmann::json resolved = params;
            resolved["group_id"] = cached->peerUin;
            resolved["file_id"] = fileId;
            if (getJsonString(resolved, "name").empty() && !cached->segment.fileName.empty()) {
                resolved["name"] = cached->segment.fileName;
            }
            if (getJsonU64(resolved, "busid") == 0 && cached->segment.busiType != 0) {
                resolved["busid"] = cached->segment.busiType;
            }
            return getGroupFileUrl(client, resolved, std::move(finish));
        }
    }
    return getPrivateFileUrl(client, params, std::move(finish));
}

namespace {

constexpr std::size_t kMaxDownloadBytes = 100U * 1024U * 1024U;

std::string sanitizeDownloadName(std::string_view raw) {
    const auto slash = raw.find_last_of("/\\");
    std::string_view base = slash == std::string_view::npos ? raw : raw.substr(slash + 1);
    std::string out;
    out.reserve(base.size());
    for (unsigned char ch : base) {
        if (ch < 0x20U || ch == 0x7FU || ch == ':' || ch == '*' || ch == '?' ||
            ch == '"' || ch == '<' || ch == '>' || ch == '|') {
            out.push_back('_');
        } else {
            out.push_back(static_cast<char>(ch));
        }
    }
    if (out.empty() || out == "." || out == "..") {
        return {};
    }
    return out;
}

std::string deriveNameFromUrl(std::string_view url) {
    std::string_view path = url;
    if (const auto scheme = path.find("://"); scheme != std::string_view::npos) {
        const auto firstSlash = path.find('/', scheme + 3);
        path = firstSlash == std::string_view::npos ? std::string_view{} : path.substr(firstSlash);
    }
    if (const auto q = path.find_first_of("?#"); q != std::string_view::npos) {
        path = path.substr(0, q);
    }
    return sanitizeDownloadName(path);
}

std::unordered_map<std::string, std::string> parseDownloadHeaders(const nlohmann::json& params) {
    std::unordered_map<std::string, std::string> headers;
    if (!params.is_object() || !params.contains("headers")) return headers;
    const auto& raw = params.at("headers");
    if (raw.is_object()) {
        for (auto it = raw.begin(); it != raw.end(); ++it) {
            if (it.value().is_string()) headers[it.key()] = it.value().get<std::string>();
        }
        return headers;
    }
    if (raw.is_array()) {
        for (const auto& item : raw) {
            if (!item.is_string()) continue;
            const std::string line = item.get<std::string>();
            const auto colon = line.find('=');
            const auto sep = line.find(':');
            const auto pos = (sep != std::string::npos) ? sep : colon;
            if (pos == std::string::npos || pos == 0) continue;
            std::string key = line.substr(0, pos);
            std::string val = line.substr(pos + 1);
            while (!val.empty() && (val.front() == ' ' || val.front() == '\t')) val.erase(val.begin());
            headers[std::move(key)] = std::move(val);
        }
    }
    return headers;
}

std::filesystem::path resolveDownloadDir() {
    if (const char* envDir = std::getenv("DEEPSUKI_DOWNLOAD_DIR"); envDir != nullptr && envDir[0] != '\0') {
        return std::filesystem::path(envDir);
    }
    std::error_code ec;
    const std::filesystem::path containerDir("/files");
    if (std::filesystem::exists(containerDir, ec) && std::filesystem::is_directory(containerDir, ec)) {
        return containerDir;
    }
    return std::filesystem::temp_directory_path() / "deepsuki-downloads";
}

std::expected<std::string, std::string> saveDownloadedBytes(
    std::span<const std::uint8_t> bytes,
    std::string fileName) {
    static std::atomic<std::uint64_t> counter{0};
    const auto dir = resolveDownloadDir();
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) return std::unexpected("Failed to create download directory: " + ec.message());
    if (fileName.empty()) {
        const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        fileName = "file-" + std::to_string(stamp) + "-" + std::to_string(++counter);
    }
    const auto target = dir / fileName;
    const auto tmp = dir / (fileName + ".tmp." + std::to_string(++counter));
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return std::unexpected(std::string("Failed to open temporary download file"));
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!out) {
            std::filesystem::remove(tmp, ec);
            return std::unexpected(std::string("Failed to write downloaded file"));
        }
    }
    std::filesystem::rename(tmp, target, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return std::unexpected("Failed to finalize downloaded file: " + ec.message());
    }
    return target.string();
}

}  // namespace

void downloadFile(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const std::string explicitName = sanitizeDownloadName(getJsonString(params, "name"));
    std::string base64 = getJsonString(params, "base64");
    const std::string url = getJsonString(params, "url");
    if (base64.empty() && url.rfind("base64://", 0) == 0) {
        base64 = url.substr(9);
    }
    if (!base64.empty()) {
        auto bytes = net::decodeResourceBase64(base64);
        if (!bytes.has_value()) { finish(errResp(10002, bytes.error())); return; }
        auto saved = saveDownloadedBytes(*bytes, explicitName);
        if (!saved.has_value()) { finish(errResp(10003, saved.error())); return; }
        finish(okResp({{"file", std::move(*saved)}}));
        return;
    }
    if (url.empty()) {
        finish(errResp(10002, "Missing required parameter 'url' or 'base64'"));
        return;
    }
    if (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) {
        finish(errResp(10002, "Only http://, https://, and base64 downloads are supported"));
        return;
    }
    if (!client.session() || !client.session()->eventLoop()) {
        finish(errResp(10003, "BotSession event loop is unavailable"));
        return;
    }
    std::string name = explicitName.empty() ? deriveNameFromUrl(url) : explicitName;
    auto headers = parseDownloadHeaders(params);
    net::asyncHttp(
        client.session()->eventLoop(),
        "GET",
        url,
        std::move(headers),
        {},
        kMaxDownloadBytes,
        [finish = std::move(finish), name = std::move(name)](auto response) mutable {
            if (!response.has_value()) { finish(errResp(10003, response.error())); return; }
            if (response->status < 200 || response->status >= 300) {
                finish(errResp(10003, "download HTTP status " + std::to_string(response->status)));
                return;
            }
            const auto bytes = std::span<const std::uint8_t>(
                reinterpret_cast<const std::uint8_t*>(response->body.data()),
                response->body.size());
            auto saved = saveDownloadedBytes(bytes, std::move(name));
            if (!saved.has_value()) { finish(errResp(10003, saved.error())); return; }
            finish(okResp({{"file", std::move(*saved)}}));
        }, client.session()->httpProxy());
}

void mutateGroupFiles(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    if (groupId == 0 || !client.session()) { finish(errResp(10002, "Missing 'group_id'")); return; }
    msf::SsoRequestOptions opts;
    opts.protocol = codec::ServiceProtocol::Protocol12;
    opts.encrypt = codec::EncryptType::D2Key;
    opts.signIfWhitelisted = true;
    std::uint32_t responseField = 1;
    if (action == "delete_group_file") {
        const std::string fileId = getJsonString(params, "file_id");
        if (fileId.empty()) { finish(errResp(10002, "Missing 'file_id'")); return; }
        const uint32_t busId = static_cast<uint32_t>(getJsonU64(params, "busid"));
        opts.command = "OidbSvcTrpcTcp.0x6d6_3";
        opts.payload = protocol::buildGroupFileDeleteOidb(groupId, fileId, busId);
        responseField = 4;
    } else if (action == "move_group_file") {
        const std::string fileId = getJsonString(params, "file_id");
        std::string parentFolder = getJsonString(params, "parent_directory");
        if (parentFolder.empty()) parentFolder = getJsonString(params, "folder_id");
        std::string destFolder = getJsonString(params, "target_directory");
        if (destFolder.empty()) destFolder = getJsonString(params, "dest_folder_id");
        if (fileId.empty() || destFolder.empty()) {
            finish(errResp(10002, "Missing 'file_id' or destination folder"));
            return;
        }
        if (parentFolder.empty()) parentFolder = "/";
        const uint32_t busId = static_cast<uint32_t>(getJsonU64(params, "busid"));
        opts.command = "OidbSvcTrpcTcp.0x6d6_5";
        opts.payload = protocol::buildGroupFileMoveOidb(groupId, fileId, parentFolder, destFolder, busId);
        responseField = 6;
    } else if (action == "rename_group_file") {
        const std::string fileId = getJsonString(params, "file_id");
        std::string parentFolder = getJsonString(params, "parent_directory");
        if (parentFolder.empty()) parentFolder = getJsonString(params, "folder_id");
        std::string newName = getJsonString(params, "new_file_name");
        if (newName.empty()) newName = getJsonString(params, "name");
        if (fileId.empty() || newName.empty()) {
            finish(errResp(10002, "Missing 'file_id' or 'new_file_name'"));
            return;
        }
        const uint32_t busId = static_cast<uint32_t>(getJsonU64(params, "busid"));
        opts.command = "OidbSvcTrpcTcp.0x6d6_4";
        opts.payload = protocol::buildGroupFileRenameOidb(groupId, fileId, parentFolder, newName, busId);
        responseField = 5;
    } else if (action == "trans_group_file" || action == "persist_group_file") {
        const std::string fileId = getJsonString(params, "file_id");
        if (fileId.empty()) { finish(errResp(10002, "Missing 'file_id'")); return; }
        const uint32_t busId = static_cast<uint32_t>(getJsonU64(params, "busid"));
        opts.command = "OidbSvcTrpcTcp.0x6d9_0";
        opts.payload = protocol::buildGroupFilePersistOidb(groupId, fileId, busId);
        responseField = 1;
    } else if (action == "delete_group_folder") {
        const std::string folderId = getJsonString(params, "folder_id");
        if (folderId.empty()) { finish(errResp(10002, "Missing 'folder_id'")); return; }
        opts.command = "OidbSvcTrpcTcp.0x6d7_1";
        opts.payload = protocol::buildGroupFolderDeleteOidb(groupId, folderId);
        responseField = 2;
    } else if (action == "rename_group_file_folder") {
        const std::string folderId = getJsonString(params, "folder_id");
        std::string newName = getJsonString(params, "new_folder_name");
        if (newName.empty()) newName = getJsonString(params, "name");
        if (folderId.empty() || newName.empty()) {
            finish(errResp(10002, "Missing 'folder_id' or 'new_folder_name'"));
            return;
        }
        opts.command = "OidbSvcTrpcTcp.0x6d7_2";
        opts.payload = protocol::buildGroupFolderRenameOidb(groupId, folderId, newName);
        responseField = 3;
    } else {
        const std::string name = getJsonString(params, "name");
        if (name.empty()) { finish(errResp(10002, "Missing folder name")); return; }
        opts.command = "OidbSvcTrpcTcp.0x6d7_0";
        opts.payload = protocol::buildGroupFolderCreateOidb(groupId, getJsonString(params, "folder_id"), name);
        responseField = 1;
    }
    const std::string command = opts.command;
    client.session()->sendSsoRequest(std::move(opts), [finish = std::move(finish), responseField, command](auto resp) {
        if (!resp.has_value() || resp->retcode != 0) {
            finish(errResp(10003, resp.has_value() ? "group file operation failed" : resp.error().message));
            return;
        }
        auto parsed = protocol::parseGroupFsAck(resp->payload, responseField, command);
        if (!parsed.has_value()) { finish(errResp(10003, parsed.error())); return; }
        finish(okResp(nullptr));
    });
}

} // namespace deepsuki::qqnt::onebot11
