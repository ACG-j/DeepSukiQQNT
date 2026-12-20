module;
#include <cstdint>
#include <nlohmann/json.hpp>

module deepsuki.qqnt.onebot11.action_files;
import std;
import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.net.resource_loader;
import deepsuki.qqnt.onebot11.action_params;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.protocol.group_fs;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.media_pipeline;
import deepsuki.qqnt.runtime.media_upload;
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
                                  std::string name = explicitName;
                                  if (name.empty()) {
                                      const auto slash = ref.find_last_of("/\\");
                                      name = slash == std::string::npos ? ref : ref.substr(slash + 1);
                                  }
                                  runtime::uploadGroupFileBytes(
                                      session, groupId, folder, name, std::move(*bytes),
                                      [finish = std::move(finish)](auto id) {
                                          if (!id.has_value()) {
                                              finish(errResp(10003, id.error()));
                                              return;
                                          }
                                          finish(okResp({{"file_id", *id}}));
                                      });
                              });
            return;
        }
    }
    runtime::prepareOutboundSegments(
        client.session(),
        isGroup ? protocol::ChatType::Group : protocol::ChatType::Private,
        isGroup ? groupId : userId,
        client.contacts().resolveUid(userId),
        {seg},
        {},
        [finish = std::move(finish)](auto prepared) {
            if (!prepared.has_value()) { finish(errResp(10003, prepared.error())); return; }
            std::string fileId;
            if (!prepared->segments.empty()) fileId = prepared->segments.front().fileId;
            finish(okResp({{"file_id", fileId}}));
        });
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
    client.session()->sendSsoRequest(std::move(opts), [finish = std::move(finish)](auto resp) {
        if (!resp.has_value() || resp->retcode != 0) {
            finish(errResp(10003, resp.has_value() ? "group file list failed" : resp.error().message));
            return;
        }
        auto parsed = protocol::parseGroupFileListOidb(resp->payload);
        if (!parsed.has_value()) { finish(errResp(10003, parsed.error())); return; }
        auto toJson = [](const protocol::GroupFsEntry& entry) {
            return nlohmann::json{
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
        for (const auto& file : parsed->files) files.push_back(toJson(file));
        for (const auto& folder : parsed->folders) folders.push_back(toJson(folder));
        finish(okResp({{"files", std::move(files)}, {"folders", std::move(folders)}, {"end", parsed->end}}));
    });
}

void getGroupFileUrl(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    const std::string fileId = getJsonString(params, "file_id");
    const std::string fileName = getJsonString(params, "name");
    if (groupId == 0 || fileId.empty() || !client.session()) {
        finish(errResp(10002, "Missing 'group_id' or 'file_id'"));
        return;
    }
    msf::SsoRequestOptions opts;
    opts.command = "OidbSvcTrpcTcp.0x6d6_2";
    opts.payload = protocol::buildGroupFileDownloadOidb(groupId, fileId);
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
    const std::string fileHash = getJsonString(params, "file_hash");
    const std::string fileName = getJsonString(params, "name");
    if (fileId.empty() || !client.session()) {
        finish(errResp(10002, "Missing 'file_id'"));
        return;
    }
    msf::SsoRequestOptions opts;
    opts.command = "OidbSvcTrpcTcp.0xe37_1200";
    opts.payload = protocol::buildOfflineFileDownloadOidb(client.session()->uid(), fileId, fileHash);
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
        opts.command = "OidbSvcTrpcTcp.0x6d6_3";
        opts.payload = protocol::buildGroupFileDeleteOidb(groupId, fileId);
        responseField = 4;
    } else if (action == "delete_group_folder") {
        const std::string folderId = getJsonString(params, "folder_id");
        if (folderId.empty()) { finish(errResp(10002, "Missing 'folder_id'")); return; }
        opts.command = "OidbSvcTrpcTcp.0x6d7_1";
        opts.payload = protocol::buildGroupFolderDeleteOidb(groupId, folderId);
        responseField = 2;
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
