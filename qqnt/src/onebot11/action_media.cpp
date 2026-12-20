module;
#include <nlohmann/json.hpp>

module deepsuki.qqnt.onebot11.action_media;
import std;
import deepsuki.qqnt.onebot11.action_params;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.rich_media;
import deepsuki.qqnt.protocol.social_ops;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.message_id_store;

namespace deepsuki::qqnt::onebot11 {

void canSendMedia(
    ActionCompletion finish) {
    finish(okResp({{"yes", true}}));
}

void getImage(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    auto file = getJsonString(params, "file");
    if (file.empty()) file = getJsonString(params, "file_id");
    if (file.empty()) {
        finish(errResp(10002, "Missing required parameter 'file'"));
        return;
    }
    auto image = client.messageStore().findImage(file);
    if (!image) {
        finish(errResp(10004, "Image not found in message cache"));
        return;
    }
    const auto& seg = image->segment;
    nlohmann::json data = {{"file", file}, {"file_id", file}, {"file_name", seg.fileName},
                           {"file_size", seg.fileSize}};
    const bool isGroup = image->chatType == protocol::ChatType::Group;
    client.resolveImageDownloadUrl(isGroup, image->peerUin, std::move(image->segment),
        [finish = std::move(finish), data = std::move(data)](std::string url) mutable {
            if (url.empty()) {
                finish(errResp(10003, "Image download URL unavailable"));
                return;
            }
            data["url"] = std::move(url);
            finish(okResp(std::move(data)));
        });
}

void getRecord(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    auto file = getJsonString(params, "file");
    if (file.empty()) file = getJsonString(params, "file_id");
    if (file.empty()) {
        finish(errResp(10002, "Missing required parameter 'file'"));
        return;
    }
    std::string outFormat = getJsonString(params, "out_format");
    std::transform(outFormat.begin(), outFormat.end(), outFormat.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    if (!outFormat.empty() && outFormat != "silk" && outFormat != "amr") {
        finish(errResp(
            10003,
            "Transcoding record to '" + outFormat + "' is not built in; omit out_format (or use silk/amr) to fetch the original record URL"));
        return;
    }
    auto record = client.messageStore().findRecord(file);
    if (!record) {
        finish(errResp(10004, "Record not found in message cache"));
        return;
    }
    const auto& seg = record->segment;
    nlohmann::json data = {{"file", file}, {"file_id", file}, {"file_name", seg.fileName},
                           {"file_size", seg.fileSize}, {"duration", seg.duration}};
    const bool isGroup = record->chatType == protocol::ChatType::Group;
    client.resolveRecordDownloadUrl(isGroup, record->peerUin, std::move(record->segment),
        [finish = std::move(finish), data = std::move(data)](std::string url) mutable {
            if (url.empty()) {
                finish(errResp(10003, "Record download URL unavailable"));
                return;
            }
            data["url"] = std::move(url);
            finish(okResp(std::move(data)));
        });
}

void getRKeys(
    runtime::BotClient& client,
    ActionCompletion finish) {
    client.fetchRKeys([finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        nlohmann::json keys = nlohmann::json::array();
        for (const auto& key : *res) {
            keys.push_back({
                {"type", key.type},
                {"ttl", key.ttlSeconds},
                {"store_id", key.storeId},
                {"create_time", key.createTime},
                {"rkey", key.rkey},
            });
        }
        finish(okResp({{"rkeys", std::move(keys)}}));
    });
}

void ocrImage(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const std::string image = getJsonString(params, "image");
    if (image.empty()) { finish(errResp(10002, "Missing 'image'")); return; }
    client.ocrImage(image, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        nlohmann::json texts = nlohmann::json::array();
        for (const auto& text : res->texts) {
            nlohmann::json points = nlohmann::json::array();
            for (const auto& point : text.points) {
                points.push_back({{"x", point.x}, {"y", point.y}});
            }
            texts.push_back({{"text", text.text}, {"confidence", text.confidence}, {"coordinates", std::move(points)}});
        }
        finish(okResp({{"language", res->language}, {"texts", std::move(texts)}}));
    });
}

} // namespace deepsuki::qqnt::onebot11
