module;
#include <cstdint>

module deepsuki.qqnt.milky.api_files;
import std;
import nlohmann.json;
import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.milky.protocol_adapter;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.protocol.group_fs;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.file_upload;
import deepsuki.qqnt.runtime.message_id_store;
import deepsuki.qqnt.session.bot_session;

namespace deepsuki::qqnt::milky::detail {
namespace {

msf::SsoRequestOptions makeOidbOpts(std::string command, std::vector<std::uint8_t> payload) {
    msf::SsoRequestOptions opts;
    opts.command = std::move(command);
    opts.payload = std::move(payload);
    opts.protocol = codec::ServiceProtocol::Protocol12;
    opts.encrypt = codec::EncryptType::D2Key;
    opts.signIfWhitelisted = true;
    return opts;
}

void sendGroupFsMutation(
    const std::shared_ptr<session::BotSession>& session,
    msf::SsoRequestOptions opts,
    std::uint32_t responseField,
    std::function<void(nlohmann::json)> reply) {
    const std::string command = opts.command;
    session->sendSsoRequest(
        std::move(opts),
        [reply = std::move(reply), responseField, command](auto resp) {
            if (!resp.has_value() || resp->retcode != 0) {
                reply(milkyErr(-500, resp.has_value() ? "group file operation failed" : resp.error().message));
                return;
            }
            auto parsed = protocol::parseGroupFsAck(resp->payload, responseField, command);
            if (!parsed.has_value()) {
                reply(milkyErr(-500, parsed.error()));
                return;
            }
            reply(milkyOk(nlohmann::json::object()));
        });
}

} // namespace

bool dispatchFileApi(
    const std::shared_ptr<runtime::BotClient>& client,
    const std::string& name,
    const nlohmann::json& req,
    std::function<void(nlohmann::json)> reply) {
    if (name == "upload_private_file") {
        const std::uint64_t userId = jU64(req, "user_id");
        const std::string fileUri = jStr(req, "file_uri");
        const std::string fileName = jStr(req, "file_name");
        if (userId == 0 || fileUri.empty() || fileName.empty()) {
            reply(milkyErr(-400, "Missing 'user_id', 'file_uri', or 'file_name'"));
            return true;
        }
        if (!client->session()) {
            reply(milkyErr(-500, "BotSession not authenticated"));
            return true;
        }
        auto runUpload = [client, userId, fileUri, fileName, reply = std::move(reply)](std::string peerUid) mutable {
            runtime::uploadPrivateFileRef(
                client->session(),
                userId,
                std::move(peerUid),
                std::move(fileUri),
                std::move(fileName),
                [reply = std::move(reply)](auto res) {
                    if (!res.has_value()) {
                        reply(milkyErr(-500, res.error()));
                        return;
                    }
                    reply(milkyOk({{"file_id", res->fileId}}));
                });
        };
        const std::string cachedUid = client->contacts().resolveUid(userId);
        if (cachedUid.empty()) {
            client->fetchFriends(true, [client, userId, runUpload = std::move(runUpload)](auto) mutable {
                runUpload(client->contacts().resolveUid(userId));
            });
        } else {
            runUpload(cachedUid);
        }
        return true;
    }

    if (name == "upload_group_file") {
        const std::uint64_t groupId = jU64(req, "group_id");
        const std::string folderId = jStr(req, "parent_folder_id", "/");
        const std::string fileUri = jStr(req, "file_uri");
        const std::string fileName = jStr(req, "file_name");
        if (groupId == 0 || fileUri.empty() || fileName.empty()) {
            reply(milkyErr(-400, "Missing 'group_id', 'file_uri', or 'file_name'"));
            return true;
        }
        if (!client->session()) {
            reply(milkyErr(-500, "BotSession not authenticated"));
            return true;
        }
        runtime::uploadGroupFileRef(
            client->session(),
            groupId,
            folderId.empty() ? "/" : folderId,
            fileUri,
            fileName,
            [reply = std::move(reply)](auto res) {
                if (!res.has_value()) {
                    reply(milkyErr(-500, res.error()));
                    return;
                }
                reply(milkyOk({{"file_id", res->fileId}}));
            });
        return true;
    }

    if (name == "get_private_file_download_url") {
        const std::uint64_t userId = jU64(req, "user_id");
        const std::string fileId = jStr(req, "file_id");
        std::string fileHash = jStr(req, "file_hash");
        const bool isSelfSend = jBool(req, "is_self_send", false);
        if (userId == 0 || fileId.empty()) {
            reply(milkyErr(-400, "Missing 'user_id' or 'file_id'"));
            return true;
        }
        if (!client->session()) {
            reply(milkyErr(-500, "BotSession not authenticated"));
            return true;
        }
        std::string receiverUid = client->session()->uid();
        std::string fileName;
        if (auto cached = client->messageStore().findFile(fileId);
            cached.has_value() && cached->chatType != protocol::ChatType::Group) {
            if (fileHash.empty()) fileHash = cached->segment.fileHash;
            fileName = cached->segment.fileName;
            if (isSelfSend && !cached->peerUid.empty()) {
                receiverUid = cached->peerUid;
            }
        } else if (isSelfSend) {
            const std::string peerUid = client->contacts().resolveUid(userId);
            if (!peerUid.empty()) receiverUid = peerUid;
        }
        auto opts = makeOidbOpts(
            "OidbSvcTrpcTcp.0xe37_1200",
            protocol::buildOfflineFileDownloadOidb(receiverUid, fileId, fileHash));
        client->session()->sendSsoRequest(
            std::move(opts),
            [reply = std::move(reply), fileName = std::move(fileName)](auto resp) {
                if (!resp.has_value() || resp->retcode != 0) {
                    reply(milkyErr(-500, resp.has_value() ? "private file url failed" : resp.error().message));
                    return;
                }
                auto parsed = protocol::parseOfflineFileDownloadOidb(resp->payload, fileName);
                if (!parsed.has_value()) {
                    reply(milkyErr(-500, parsed.error()));
                    return;
                }
                reply(milkyOk({{"download_url", parsed->url}}));
            });
        return true;
    }

    if (name == "get_group_file_download_url") {
        const std::uint64_t groupId = jU64(req, "group_id");
        const std::string fileId = jStr(req, "file_id");
        if (groupId == 0 || fileId.empty()) {
            reply(milkyErr(-400, "Missing 'group_id' or 'file_id'"));
            return true;
        }
        if (!client->session()) {
            reply(milkyErr(-500, "BotSession not authenticated"));
            return true;
        }
        std::uint32_t busId = 102;
        std::string fileName;
        if (auto cached = client->messageStore().findFile(fileId); cached.has_value()) {
            if (cached->segment.busiType != 0) busId = cached->segment.busiType;
            fileName = cached->segment.fileName;
        }
        auto opts = makeOidbOpts(
            "OidbSvcTrpcTcp.0x6d6_2",
            protocol::buildGroupFileDownloadOidb(groupId, fileId, busId));
        client->session()->sendSsoRequest(
            std::move(opts),
            [reply = std::move(reply), fileName = std::move(fileName)](auto resp) {
                if (!resp.has_value() || resp->retcode != 0) {
                    reply(milkyErr(-500, resp.has_value() ? "group file url failed" : resp.error().message));
                    return;
                }
                auto parsed = protocol::parseGroupFileDownloadOidb(resp->payload, fileName);
                if (!parsed.has_value()) {
                    reply(milkyErr(-500, parsed.error()));
                    return;
                }
                reply(milkyOk({{"download_url", *parsed}}));
            });
        return true;
    }

    if (name == "get_group_files") {
        const std::uint64_t groupId = jU64(req, "group_id");
        const std::string parentFolderId = jStr(req, "parent_folder_id", "/");
        if (groupId == 0) {
            reply(milkyErr(-400, "Missing 'group_id'"));
            return true;
        }
        if (!client->session()) {
            reply(milkyErr(-500, "BotSession not authenticated"));
            return true;
        }
        auto opts = makeOidbOpts(
            "OidbSvcTrpcTcp.0x6d8_1",
            protocol::buildGroupFileListOidb(groupId, parentFolderId.empty() ? "/" : parentFolderId, 0, 50));
        client->session()->sendSsoRequest(
            std::move(opts),
            [groupId, reply = std::move(reply)](auto resp) {
                if (!resp.has_value() || resp->retcode != 0) {
                    reply(milkyErr(-500, resp.has_value() ? "group file list failed" : resp.error().message));
                    return;
                }
                auto parsed = protocol::parseGroupFileListOidb(resp->payload);
                if (!parsed.has_value()) {
                    reply(milkyErr(-500, parsed.error()));
                    return;
                }
                nlohmann::json files = nlohmann::json::array();
                for (const auto& f : parsed->files) {
                    files.push_back({
                        {"group_id", groupId},
                        {"file_id", f.id},
                        {"file_name", f.name},
                        {"parent_folder_id", f.parentId},
                        {"file_size", f.size},
                        {"uploaded_time", f.uploadTime},
                        {"uploader_id", f.uploaderUin},
                        {"downloaded_times", f.downloadTimes},
                    });
                }
                nlohmann::json folders = nlohmann::json::array();
                for (const auto& d : parsed->folders) {
                    folders.push_back({
                        {"group_id", groupId},
                        {"folder_id", d.id},
                        {"parent_folder_id", d.parentId},
                        {"folder_name", d.name},
                        {"created_time", d.uploadTime},
                        {"last_modified_time", d.modifyTime},
                        {"creator_id", d.uploaderUin},
                        {"file_count", 0},
                    });
                }
                reply(milkyOk({{"files", std::move(files)}, {"folders", std::move(folders)}}));
            });
        return true;
    }

    if (name == "move_group_file") {
        const std::uint64_t groupId = jU64(req, "group_id");
        const std::string fileId = jStr(req, "file_id");
        const std::string parentFolderId = jStr(req, "parent_folder_id", "/");
        const std::string targetFolderId = jStr(req, "target_folder_id", "/");
        if (groupId == 0 || fileId.empty()) {
            reply(milkyErr(-400, "Missing 'group_id' or 'file_id'"));
            return true;
        }
        if (!client->session()) { reply(milkyErr(-500, "BotSession not authenticated")); return true; }
        sendGroupFsMutation(
            client->session(),
            makeOidbOpts("OidbSvcTrpcTcp.0x6d6_5",
                         protocol::buildGroupFileMoveOidb(
                             groupId, fileId,
                             parentFolderId.empty() ? "/" : parentFolderId,
                             targetFolderId.empty() ? "/" : targetFolderId)),
            6, std::move(reply));
        return true;
    }

    if (name == "rename_group_file") {
        const std::uint64_t groupId = jU64(req, "group_id");
        const std::string fileId = jStr(req, "file_id");
        const std::string parentFolderId = jStr(req, "parent_folder_id", "/");
        const std::string newName = jStr(req, "new_file_name");
        if (groupId == 0 || fileId.empty() || newName.empty()) {
            reply(milkyErr(-400, "Missing 'group_id', 'file_id', or 'new_file_name'"));
            return true;
        }
        if (!client->session()) { reply(milkyErr(-500, "BotSession not authenticated")); return true; }
        sendGroupFsMutation(
            client->session(),
            makeOidbOpts("OidbSvcTrpcTcp.0x6d6_4",
                         protocol::buildGroupFileRenameOidb(
                             groupId, fileId,
                             parentFolderId.empty() ? "/" : parentFolderId,
                             newName)),
            5, std::move(reply));
        return true;
    }

    if (name == "delete_group_file") {
        const std::uint64_t groupId = jU64(req, "group_id");
        const std::string fileId = jStr(req, "file_id");
        if (groupId == 0 || fileId.empty()) {
            reply(milkyErr(-400, "Missing 'group_id' or 'file_id'"));
            return true;
        }
        if (!client->session()) { reply(milkyErr(-500, "BotSession not authenticated")); return true; }
        sendGroupFsMutation(
            client->session(),
            makeOidbOpts("OidbSvcTrpcTcp.0x6d6_3", protocol::buildGroupFileDeleteOidb(groupId, fileId)),
            4, std::move(reply));
        return true;
    }

    if (name == "persist_group_file") {
        const std::uint64_t groupId = jU64(req, "group_id");
        const std::string fileId = jStr(req, "file_id");
        if (groupId == 0 || fileId.empty()) {
            reply(milkyErr(-400, "Missing 'group_id' or 'file_id'"));
            return true;
        }
        if (!client->session()) { reply(milkyErr(-500, "BotSession not authenticated")); return true; }
        sendGroupFsMutation(
            client->session(),
            makeOidbOpts("OidbSvcTrpcTcp.0x6d9_0", protocol::buildGroupFilePersistOidb(groupId, fileId)),
            1, std::move(reply));
        return true;
    }

    if (name == "create_group_folder") {
        const std::uint64_t groupId = jU64(req, "group_id");
        const std::string folderName = jStr(req, "folder_name");
        if (groupId == 0 || folderName.empty()) {
            reply(milkyErr(-400, "Missing 'group_id' or 'folder_name'"));
            return true;
        }
        if (!client->session()) { reply(milkyErr(-500, "BotSession not authenticated")); return true; }
        auto opts = makeOidbOpts(
            "OidbSvcTrpcTcp.0x6d7_0",
            protocol::buildGroupFolderCreateOidb(groupId, "/", folderName));
        client->session()->sendSsoRequest(
            std::move(opts),
            [reply = std::move(reply)](auto resp) {
                if (!resp.has_value() || resp->retcode != 0) {
                    reply(milkyErr(-500, resp.has_value() ? "create group folder failed" : resp.error().message));
                    return;
                }
                auto parsed = protocol::parseGroupFsAck(resp->payload, 1, "OidbSvcTrpcTcp.0x6d7_0");
                if (!parsed.has_value()) {
                    reply(milkyErr(-500, parsed.error()));
                    return;
                }
                reply(milkyOk({{"folder_id", ""}}));
            });
        return true;
    }

    if (name == "rename_group_folder") {
        const std::uint64_t groupId = jU64(req, "group_id");
        const std::string folderId = jStr(req, "folder_id");
        const std::string newName = jStr(req, "new_folder_name");
        if (groupId == 0 || folderId.empty() || newName.empty()) {
            reply(milkyErr(-400, "Missing 'group_id', 'folder_id', or 'new_folder_name'"));
            return true;
        }
        if (!client->session()) { reply(milkyErr(-500, "BotSession not authenticated")); return true; }
        sendGroupFsMutation(
            client->session(),
            makeOidbOpts("OidbSvcTrpcTcp.0x6d7_2", protocol::buildGroupFolderRenameOidb(groupId, folderId, newName)),
            3, std::move(reply));
        return true;
    }

    if (name == "delete_group_folder") {
        const std::uint64_t groupId = jU64(req, "group_id");
        const std::string folderId = jStr(req, "folder_id");
        if (groupId == 0 || folderId.empty()) {
            reply(milkyErr(-400, "Missing 'group_id' or 'folder_id'"));
            return true;
        }
        if (!client->session()) { reply(milkyErr(-500, "BotSession not authenticated")); return true; }
        sendGroupFsMutation(
            client->session(),
            makeOidbOpts("OidbSvcTrpcTcp.0x6d7_1", protocol::buildGroupFolderDeleteOidb(groupId, folderId)),
            2, std::move(reply));
        return true;
    }

    return false;
}

} // namespace deepsuki::qqnt::milky::detail
