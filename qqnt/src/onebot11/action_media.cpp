module;

module deepsuki.qqnt.onebot11.action_media;
import std;
import deepsuki.qqnt.onebot11.action_params;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.protocol.audio_codec;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.rich_media;
import deepsuki.qqnt.protocol.social_ops;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.message_id_store;

import nlohmann.json;

namespace deepsuki::qqnt::onebot11 {
namespace {

std::string encodeBase64(std::span<const std::uint8_t> bytes) {
    static constexpr char kTable[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((bytes.size() + 2U) / 3U) * 4U);
    for (std::size_t i = 0; i < bytes.size(); i += 3) {
        const std::uint32_t b0 = bytes[i];
        const std::uint32_t b1 = (i + 1 < bytes.size()) ? bytes[i + 1] : 0U;
        const std::uint32_t b2 = (i + 2 < bytes.size()) ? bytes[i + 2] : 0U;
        const std::uint32_t triple = (b0 << 16) | (b1 << 8) | b2;
        out.push_back(kTable[(triple >> 18) & 0x3FU]);
        out.push_back(kTable[(triple >> 12) & 0x3FU]);
        out.push_back((i + 1 < bytes.size()) ? kTable[(triple >> 6) & 0x3FU] : '=');
        out.push_back((i + 2 < bytes.size()) ? kTable[triple & 0x3FU] : '=');
    }
    return out;
}

}  // namespace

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
    if (seg.isFlash) {
        data["is_flash"] = true;
        data["sub_type"] = "flash";
    }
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
    const bool wantsTranscode = outFormat == "wav" || outFormat == "pcm";
    if (!outFormat.empty() && outFormat != "silk" && outFormat != "amr" && !wantsTranscode) {
        finish(errResp(
            10003,
            "Transcoding record to '" + outFormat + "' is not built in; supported formats: silk, amr, wav, pcm"));
        return;
    }
    const std::uint32_t sampleRate = static_cast<std::uint32_t>(getJsonU64(params, "sample_rate", 24000));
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
        [&client, finish = std::move(finish), data = std::move(data),
         outFormat = std::move(outFormat), wantsTranscode, sampleRate](std::string url) mutable {
            if (url.empty()) {
                finish(errResp(10003, "Record download URL unavailable"));
                return;
            }
            data["url"] = url;
            if (!wantsTranscode) {
                finish(okResp(std::move(data)));
                return;
            }
            client.downloadMediaUrl(std::move(url),
                [finish = std::move(finish), data = std::move(data),
                 outFormat = std::move(outFormat), sampleRate](auto bytes) mutable {
                    if (!bytes.has_value()) {
                        finish(errResp(10003, "Failed to download record for transcoding: " + bytes.error()));
                        return;
                    }
                    if (outFormat == "wav") {
                        auto wav = protocol::isWavPayload(*bytes)
                                       ? std::expected<std::vector<std::uint8_t>, std::string>(std::move(*bytes))
                                       : protocol::transcodeSilkToWav(*bytes, sampleRate);
                        if (!wav.has_value()) {
                            finish(errResp(10003, "Failed to transcode record to wav: " + wav.error()));
                            return;
                        }
                        data["out_format"] = "wav";
                        data["sample_rate"] = sampleRate;
                        data["base64"] = encodeBase64(*wav);
                        finish(okResp(std::move(data)));
                        return;
                    }
                    auto pcm = protocol::decodeSilkV3ToPcm(*bytes, sampleRate);
                    if (!pcm.has_value()) {
                        finish(errResp(10003, "Failed to decode record to pcm: " + pcm.error()));
                        return;
                    }
                    const auto pcmBytes = std::span<const std::uint8_t>(
                        reinterpret_cast<const std::uint8_t*>(pcm->samples.data()),
                        pcm->samples.size() * sizeof(std::int16_t));
                    data["out_format"] = "pcm";
                    data["sample_rate"] = pcm->sampleRate;
                    data["base64"] = encodeBase64(pcmBytes);
                    finish(okResp(std::move(data)));
                });
        });
}

void getVideo(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    auto file = getJsonString(params, "file");
    if (file.empty()) file = getJsonString(params, "file_id");
    if (file.empty()) {
        finish(errResp(10002, "Missing required parameter 'file'"));
        return;
    }
    auto video = client.messageStore().findVideo(file);
    if (!video) {
        finish(errResp(10004, "Video not found in message cache"));
        return;
    }
    const auto& seg = video->segment;
    nlohmann::json data = {
        {"file", file},
        {"file_id", file},
        {"file_name", seg.fileName},
        {"file_size", seg.fileSize},
        {"width", seg.width},
        {"height", seg.height},
        {"duration", seg.duration},
    };
    const bool isGroup = video->chatType == protocol::ChatType::Group;
    client.resolveVideoDownloadUrl(
        isGroup, video->peerUin, std::move(video->segment),
        [finish = std::move(finish), data = std::move(data)](std::string url) mutable {
            if (url.empty()) {
                finish(errResp(10003, "Video download URL unavailable"));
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
