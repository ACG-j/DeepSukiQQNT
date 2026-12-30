module;
#include <cstdint>

module deepsuki.qqnt.onebot11.cq_segment_parser;
import std;
import nlohmann.json;
import deepsuki.qqnt.protocol.message_types;

namespace deepsuki::qqnt::onebot11::detail {
namespace {

uint64_t parseU64Safe(std::string_view s) noexcept {
    if (s.empty()) {
        return 0;
    }
    uint64_t out = 0;
    auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), out);
    if (ec != std::errc{} || ptr != s.data() + s.size()) {
        return 0;
    }
    return out;
}

std::string jsonFieldAsString(const nlohmann::json& obj, const char* key) {
    if (!obj.is_object() || !obj.contains(key)) {
        return {};
    }
    const auto& v = obj.at(key);
    if (v.is_string()) {
        return v.get<std::string>();
    }
    if (v.is_number_integer()) {
        return std::to_string(v.get<int64_t>());
    }
    if (v.is_number_unsigned()) {
        return std::to_string(v.get<uint64_t>());
    }
    if (v.is_boolean()) {
        return v.get<bool>() ? "1" : "0";
    }
    if (v.is_object() || v.is_array()) {
        return v.dump();
    }
    return {};
}

uint64_t jsonFieldAsU64(const nlohmann::json& obj, const char* key) {
    if (!obj.is_object() || !obj.contains(key)) {
        return 0;
    }
    const auto& v = obj.at(key);
    if (v.is_number_unsigned()) {
        return v.get<uint64_t>();
    }
    if (v.is_number_integer()) {
        const auto val = v.get<int64_t>();
        return val >= 0 ? static_cast<uint64_t>(val) : 0ULL;
    }
    if (v.is_string()) {
        return parseU64Safe(v.get<std::string>());
    }
    return 0;
}

}  // namespace

std::expected<protocol::MessageSegment, std::string> parseOneSegmentObject(const nlohmann::json& item) {
    if (!item.is_object() || !item.contains("type") || !item.at("type").is_string()) {
        return std::unexpected(std::string("Message segment must be an object with string 'type'"));
    }
    const std::string type = item.at("type").get<std::string>();
    const nlohmann::json data = item.contains("data") && item.at("data").is_object()
                                    ? item.at("data")
                                    : nlohmann::json::object();

    if (type == "text") {
        return protocol::MessageSegment::makeText(jsonFieldAsString(data, "text"));
    }
    if (type == "at") {
        const std::string qq = jsonFieldAsString(data, "qq");
        if (qq == "all") {
            return protocol::MessageSegment::makeMentionAll();
        }
        const uint64_t uin = parseU64Safe(qq);
        if (uin == 0) {
            return std::unexpected(std::string("Invalid 'at' qq value"));
        }
        return protocol::MessageSegment::makeMention(uin, {}, jsonFieldAsString(data, "name"));
    }
    if (type == "face") {
        const uint32_t id = static_cast<uint32_t>(jsonFieldAsU64(data, "id"));
        const bool isLarge = jsonFieldAsString(data, "large") == "1" ||
                             (data.contains("large") && data.at("large").is_boolean() && data.at("large").get<bool>());
        const bool isEmoji = jsonFieldAsString(data, "emoji") == "1" ||
                             (data.contains("emoji") && data.at("emoji").is_boolean() && data.at("emoji").get<bool>());
        return protocol::MessageSegment::makeFace(id, isLarge, isEmoji);
    }
    if (type == "reply") {
        const uint64_t seqOrId = jsonFieldAsU64(data, "id");
        if (seqOrId == 0) {
            return std::unexpected(std::string("Invalid 'reply' id"));
        }
        return protocol::MessageSegment::makeReply(
            seqOrId,
            jsonFieldAsU64(data, "qq"),
            {},
            jsonFieldAsU64(data, "time"),
            0,
            jsonFieldAsString(data, "text"));
    }
    if (type == "json") {
        return protocol::MessageSegment::makeLightApp(jsonFieldAsString(data, "data"));
    }
    if (type == "image") {
        protocol::MessageSegment seg;
        seg.kind = protocol::SegmentKind::Image;
        seg.fileId = jsonFieldAsString(data, "file");
        seg.url = jsonFieldAsString(data, "url");
        seg.summary = jsonFieldAsString(data, "summary");
        seg.subType = static_cast<uint32_t>(jsonFieldAsU64(data, "subType"));
        seg.isFlash = (jsonFieldAsString(data, "type") == "flash" ||
                       jsonFieldAsString(data, "sub_type") == "flash" ||
                       jsonFieldAsString(data, "is_flash") == "1");
        return seg;
    }
    if (type == "record") {
        protocol::MessageSegment seg;
        seg.kind = protocol::SegmentKind::Record;
        seg.fileId = jsonFieldAsString(data, "file");
        seg.url = jsonFieldAsString(data, "url");
        return seg;
    }
    if (type == "video") {
        protocol::MessageSegment seg;
        seg.kind = protocol::SegmentKind::Video;
        seg.fileId = jsonFieldAsString(data, "file");
        seg.url = jsonFieldAsString(data, "url");
        seg.coverRef = jsonFieldAsString(data, "cover");
        if (seg.coverRef.empty()) {
            seg.coverRef = jsonFieldAsString(data, "thumb");
        }
        seg.duration = static_cast<uint32_t>(jsonFieldAsU64(data, "duration"));
        return seg;
    }
    if (type == "file") {
        protocol::MessageSegment seg;
        seg.kind = protocol::SegmentKind::File;
        seg.fileId = jsonFieldAsString(data, "file");
        seg.fileName = jsonFieldAsString(data, "name");
        return seg;
    }
    if (type == "mface") {
        protocol::MessageSegment seg;
        seg.kind = protocol::SegmentKind::MarketFace;
        seg.summary = jsonFieldAsString(data, "summary");
        seg.fileId = jsonFieldAsString(data, "emoji_id");
        seg.packageId = static_cast<uint32_t>(jsonFieldAsU64(data, "emoji_package_id"));
        seg.key = jsonFieldAsString(data, "key");
        return seg;
    }
    if (type == "poke") {
        protocol::MessageSegment seg;
        seg.kind = protocol::SegmentKind::Poke;
        seg.busiType = static_cast<uint32_t>(jsonFieldAsU64(data, "type"));
        seg.subType = static_cast<uint32_t>(jsonFieldAsU64(data, "id"));
        seg.targetUin = jsonFieldAsU64(data, "qq");
        return seg;
    }
    if (type == "dice") {
        return protocol::MessageSegment::makeDice(
            static_cast<uint32_t>(jsonFieldAsU64(data, "result")));
    }
    if (type == "rps") {
        return protocol::MessageSegment::makeRps(
            static_cast<uint32_t>(jsonFieldAsU64(data, "result")));
    }
    if (type == "music" || type == "share") {
        const std::string title = jsonFieldAsString(data, "title");
        const std::string url = jsonFieldAsString(data, "url");
        const std::string audio = jsonFieldAsString(data, "audio");
        const std::string image = jsonFieldAsString(data, "image");
        nlohmann::json card = {
            {"app", "com.tencent.structmsg"},
            {"desc", "音乐"},
            {"view", "music"},
            {"ver", "0.0.0.1"},
            {"prompt", "[分享]" + title},
            {"meta",
             {{"music",
               {{"title", title},
                {"desc", jsonFieldAsString(data, "content")},
                {"jumpUrl", url},
                {"musicUrl", audio.empty() ? url : audio},
                {"preview", image},
                {"tag", jsonFieldAsString(data, "type").empty() ? "音乐" : jsonFieldAsString(data, "type")},
                {"appid", 100497308}}}}},
        };
        return protocol::MessageSegment::makeLightApp(card.dump());
    }
    if (type == "contact") {
        const std::string id = jsonFieldAsString(data, "id");
        const bool isGroup = jsonFieldAsString(data, "type") == "group";
        nlohmann::json card = {
            {"app", "com.tencent.contact.lua"},
            {"desc", isGroup ? "群名片" : "推荐好友"},
            {"view", "contact"},
            {"ver", "0.0.0.1"},
            {"prompt", isGroup ? "[群名片]" : "[好友推荐]"},
            {"meta", {{"contact", {{"type", isGroup ? "group" : "friend"}, {"uin", id}}}}},
        };
        return protocol::MessageSegment::makeLightApp(card.dump());
    }
    if (type == "forward" || type == "node") {
        protocol::MessageSegment seg;
        seg.kind = protocol::SegmentKind::Forward;
        if (type == "forward") {
            seg.fileId = jsonFieldAsString(data, "id");
        } else if (data.contains("id") && !data.at("id").is_null()) {
            nlohmann::json node = {{"id", data.at("id")}};
            seg.appPayload = nlohmann::json::array({node}).dump();
        } else {
            nlohmann::json node = {
                {"user_id", jsonFieldAsU64(data, "user_id") == 0 ? jsonFieldAsU64(data, "uin") : jsonFieldAsU64(data, "user_id")},
                {"nickname", jsonFieldAsString(data, "nickname").empty() ? jsonFieldAsString(data, "name") : jsonFieldAsString(data, "nickname")},
                {"content", data.contains("content") ? data.at("content") : nlohmann::json(jsonFieldAsString(data, "content"))},
            };
            seg.appPayload = nlohmann::json::array({node}).dump();
        }
        return seg;
    }
    return std::unexpected("Unsupported OneBot 11 segment type: " + type);
}

}  // namespace deepsuki::qqnt::onebot11::detail
