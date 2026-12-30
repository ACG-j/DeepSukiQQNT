module;
#include <cstdint>

module deepsuki.qqnt.onebot11.action_files;
import std;
import nlohmann.json;
import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.onebot11.action_params;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.protocol.group_fs;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.file_upload;
import deepsuki.qqnt.runtime.media_pipeline;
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
    seg.busiType = static_cast<std::uint32_t>(getJsonU64(params, "busid"));
    const bool isGroup = action == "upload_group_file";
    if (seg.fileId.empty() || (isGroup ? groupId == 0 : userId == 0)) {
        finish(errResp(10002, "Missing file path or target id"));
        return;
    }
    if (isGroup && client.session()) {
        std::string folder = getJsonString(params, "folder");
        if (folder.empty()) folder = getJsonString(params, "folder_id");
        if (!folder.empty()) {
            runtime::uploadGroupFileRef(
                client.session(), groupId, std::move(folder), std::move(seg.fileId),
                std::move(seg.fileName),
                [finish = std::move(finish)](auto uploaded) {
                    if (!uploaded.has_value()) {
                        finish(errResp(10003, uploaded.error()));
                        return;
                    }
                    finish(okResp({{"file_id", uploaded->fileId}}));
                },
                seg.busiType);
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
            [&client, isGroup, groupId, userId, peerUid, finish = std::move(finish)](auto prepared) mutable {
                if (!prepared.has_value()) { finish(errResp(10003, prepared.error())); return; }
                std::string fileId;
                if (!prepared->segments.empty()) fileId = prepared->segments.front().fileId;
                if (!fileId.empty()) {
                    protocol::BotMessage msg;
                    msg.chatType = isGroup ? protocol::ChatType::Group : protocol::ChatType::Private;
                    msg.peerUin = isGroup ? groupId : userId;
                    msg.peerUid = isGroup ? std::string{} : peerUid;
                    if (client.session()) {
                        msg.senderUin = client.session()->uin();
                        msg.senderUid = client.session()->uid();
                    }
                    msg.isOutgoing = true;
                    msg.timestamp = static_cast<std::uint64_t>(std::time(nullptr));
                    if (prepared->alreadySent.has_value()) {
                        msg.sequence = prepared->alreadySent->sequence;
                        msg.clientSequence = prepared->alreadySent->clientSequence;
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
        static_cast<uint32_t>(getJsonU64(params, "start_index")),
        static_cast<uint32_t>(getJsonU64(params, "file_count") == 0 ? 50 : getJsonU64(params, "file_count")));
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
    std::uint64_t cachedSize = 0;
    if (auto cached = client.messageStore().findFile(fileId); cached.has_value()) {
        cachedSize = cached->segment.fileSize;
    }
    msf::SsoRequestOptions opts;
    opts.command = "OidbSvcTrpcTcp.0x6d6_2";
    opts.payload = protocol::buildGroupFileDownloadOidb(groupId, fileId, busId);
    opts.protocol = codec::ServiceProtocol::Protocol12;
    opts.encrypt = codec::EncryptType::D2Key;
    opts.signIfWhitelisted = true;
    client.session()->sendSsoRequest(std::move(opts), [finish = std::move(finish), fileName, cachedSize](auto resp) {
        if (!resp.has_value() || resp->retcode != 0) {
            finish(errResp(10003, resp.has_value() ? "group file url failed" : resp.error().message));
            return;
        }
        auto parsed = protocol::parseGroupFileDownloadOidb(resp->payload, fileName);
        if (!parsed.has_value()) { finish(errResp(10003, parsed.error())); return; }
        nlohmann::json out = {{"url", *parsed}, {"file", *parsed}};
        if (!fileName.empty()) out["file_name"] = fileName;
        if (cachedSize != 0) out["file_size"] = cachedSize;
        finish(okResp(std::move(out)));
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
    std::uint64_t cachedSize = 0;
    if (auto cached = client.messageStore().findFile(fileId);
        cached.has_value() && cached->chatType != protocol::ChatType::Group) {
        if (fileHash.empty()) fileHash = cached->segment.fileHash;
        if (fileName.empty()) fileName = cached->segment.fileName;
        cachedSize = cached->segment.fileSize;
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
    client.session()->sendSsoRequest(std::move(opts), [finish = std::move(finish), fileName, cachedSize](auto resp) {
        if (!resp.has_value() || resp->retcode != 0) {
            finish(errResp(10003, resp.has_value() ? "private file url failed" : resp.error().message));
            return;
        }
        auto parsed = protocol::parseOfflineFileDownloadOidb(resp->payload, fileName);
        if (!parsed.has_value()) { finish(errResp(10003, parsed.error())); return; }
        const auto reportedSize = parsed->fileSize != 0 ? parsed->fileSize : cachedSize;
        finish(okResp({
            {"url", parsed->url},
            {"file", parsed->url},
            {"file_name", parsed->fileName},
            {"file_size", reportedSize},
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
