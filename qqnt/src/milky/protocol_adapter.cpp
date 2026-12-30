module;
#include <cstdint>

module deepsuki.qqnt.milky.protocol_adapter;
import std;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.push_events;

import nlohmann.json;

namespace deepsuki::qqnt::milky::detail {

uint64_t jU64(const nlohmann::json& j, const char* key, uint64_t def) {
    if (!j.is_object() || !j.contains(key)) return def;
    const auto& v = j.at(key);
    if (v.is_number_unsigned()) return v.get<uint64_t>();
    if (v.is_number_integer()) return v.get<int64_t>() >= 0 ? static_cast<uint64_t>(v.get<int64_t>()) : def;
    return def;
}

std::string jStr(const nlohmann::json& j, const char* key, std::string_view def) {
    if (!j.is_object() || !j.contains(key)) return std::string(def);
    const auto& v = j.at(key);
    if (v.is_string()) return v.get<std::string>();
    return std::string(def);
}

bool jBool(const nlohmann::json& j, const char* key, bool def) {
    if (!j.is_object() || !j.contains(key)) return def;
    const auto& v = j.at(key);
    return v.is_boolean() ? v.get<bool>() : def;
}

nlohmann::json milkyOk(nlohmann::json data) {
    return {{"status", "ok"}, {"retcode", 0}, {"message", nullptr}, {"data", std::move(data)}};
}

nlohmann::json milkyErr(int64_t retcode, std::string message) {
    return {{"status", "failed"}, {"retcode", retcode}, {"message", std::move(message)}, {"data", nullptr}};
}

std::expected<std::vector<protocol::MessageSegment>, std::string> parseMilkyOutgoingSegments(
    const nlohmann::json& arr) {
    if (!arr.is_array()) {
        return std::unexpected(std::string("'message' must be a JSON array"));
    }
    std::vector<protocol::MessageSegment> out;
    out.reserve(arr.size());
    for (const auto& item : arr) {
        if (!item.is_object() || !item.contains("type") || !item.at("type").is_string()) {
            return std::unexpected(std::string("Milky segment missing 'type'"));
        }
        const std::string type = item.at("type").get<std::string>();
        const nlohmann::json data =
            (item.contains("data") && item.at("data").is_object())
                ? item.at("data")
                : nlohmann::json::object();
        if (type == "text") {
            out.push_back(protocol::MessageSegment::makeText(jStr(data, "text")));
        } else if (type == "mention") {
            out.push_back(protocol::MessageSegment::makeMention(jU64(data, "user_id")));
        } else if (type == "mention_all") {
            out.push_back(protocol::MessageSegment::makeMentionAll());
        } else if (type == "face") {
            uint32_t id = static_cast<uint32_t>(jU64(data, "face_id"));
            if (id == 0) {
                const auto s = jStr(data, "face_id");
                id = static_cast<uint32_t>(std::strtoul(s.c_str(), nullptr, 10));
            }
            out.push_back(protocol::MessageSegment::makeFace(id, jBool(data, "is_large", false), false));
        } else if (type == "reply") {
            out.push_back(protocol::MessageSegment::makeReply(jU64(data, "message_seq"), 0));
        } else if (type == "light_app") {
            out.push_back(protocol::MessageSegment::makeLightApp(jStr(data, "json_payload")));
        } else if (type == "image") {
            protocol::MessageSegment seg;
            seg.kind = protocol::SegmentKind::Image;
            seg.fileId = jStr(data, "uri");
            if (seg.fileId.empty()) {
                return std::unexpected(std::string("Milky 'image' segment missing 'uri'"));
            }
            seg.subType = (jStr(data, "sub_type", "normal") == "sticker") ? 1U : 0U;
            seg.summary = jStr(data, "summary");
            out.push_back(std::move(seg));
        } else if (type == "record") {
            protocol::MessageSegment seg;
            seg.kind = protocol::SegmentKind::Record;
            seg.fileId = jStr(data, "uri");
            if (seg.fileId.empty()) {
                return std::unexpected(std::string("Milky 'record' segment missing 'uri'"));
            }
            out.push_back(std::move(seg));
        } else if (type == "video") {
            protocol::MessageSegment seg;
            seg.kind = protocol::SegmentKind::Video;
            seg.fileId = jStr(data, "uri");
            if (seg.fileId.empty()) {
                return std::unexpected(std::string("Milky 'video' segment missing 'uri'"));
            }
            seg.coverRef = jStr(data, "thumb_uri");
            out.push_back(std::move(seg));
        } else if (type == "forward") {
            if (!data.contains("messages") || !data.at("messages").is_array()) {
                return std::unexpected(std::string("Milky 'forward' segment missing 'messages' array"));
            }
            protocol::MessageSegment seg;
            seg.kind = protocol::SegmentKind::Forward;
            seg.summary = jStr(data, "title");
            seg.text = jStr(data, "summary");
            for (const auto& m : data.at("messages")) {
                if (!m.is_object()) {
                    return std::unexpected(std::string("Milky 'forward' message entry must be an object"));
                }
                auto nested = parseMilkyOutgoingSegments(
                    m.contains("segments") ? m.at("segments") : nlohmann::json::array());
                if (!nested.has_value()) {
                    return std::unexpected(nested.error());
                }
                protocol::ForwardNode node;
                node.uin = jU64(m, "user_id");
                node.name = jStr(m, "sender_name");
                node.time = jU64(m, "time");
                node.content = std::move(*nested);
                seg.forwardNodes.push_back(std::move(node));
            }
            out.push_back(std::move(seg));
        } else {
            return std::unexpected("Unsupported Milky outgoing segment type: " + type);
        }
    }
    return out;
}

nlohmann::json toMilkySegments(const std::vector<protocol::MessageSegment>& segs) {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& s : segs) {
        switch (s.kind) {
            case protocol::SegmentKind::Text:
                arr.push_back({{"type", "text"}, {"data", {{"text", s.text}}}});
                break;
            case protocol::SegmentKind::Mention:
                if (s.mentionAll) {
                    arr.push_back({{"type", "mention_all"}, {"data", nlohmann::json::object()}});
                } else {
                    arr.push_back({{"type", "mention"}, {"data", {{"user_id", s.targetUin}, {"name", s.text}}}});
                }
                break;
            case protocol::SegmentKind::Face:
                arr.push_back({{"type", "face"}, {"data", {{"face_id", std::to_string(s.faceId)}, {"is_large", s.isLargeFace}}}});
                break;
            case protocol::SegmentKind::Reply:
                arr.push_back({{"type", "reply"}, {"data", {{"message_seq", s.replySeq}}}});
                break;
            case protocol::SegmentKind::Image:
                arr.push_back({
                    {"type", "image"},
                    {"data",
                     {{"resource_id", s.fileId},
                      {"temp_url", s.url},
                      {"width", s.width},
                      {"height", s.height},
                      {"summary", s.summary},
                      {"sub_type", s.subType == 0 ? "normal" : "sticker"}}},
                });
                break;
            case protocol::SegmentKind::Record:
                arr.push_back({{"type", "record"}, {"data", {{"resource_id", s.fileId}, {"temp_url", s.url}, {"duration", s.duration}}}});
                break;
            case protocol::SegmentKind::Video:
                arr.push_back({{"type", "video"}, {"data", {{"resource_id", s.fileId}, {"temp_url", s.url}, {"width", s.width}, {"height", s.height}, {"duration", s.duration}}}});
                break;
            case protocol::SegmentKind::File: {
                nlohmann::json fileData = {
                    {"file_id", s.fileId},
                    {"file_name", s.fileName},
                    {"file_size", s.fileSize},
                };
                if (!s.fileHash.empty()) {
                    fileData["file_hash"] = s.fileHash;
                }
                arr.push_back({{"type", "file"}, {"data", std::move(fileData)}});
                break;
            }
            case protocol::SegmentKind::Forward: {
                nlohmann::json preview = nlohmann::json::array();
                for (const auto& node : s.forwardNodes) {
                    std::string line = node.name.empty() ? std::to_string(node.uin) : node.name;
                    if (!node.content.empty() && !node.content.front().text.empty()) {
                        line += ": " + node.content.front().text;
                    }
                    preview.push_back(std::move(line));
                }
                arr.push_back({
                    {"type", "forward"},
                    {"data", {
                        {"forward_id", s.fileId},
                        {"title", s.summary},
                        {"preview", std::move(preview)},
                        {"summary", s.text},
                    }},
                });
                break;
            }
            case protocol::SegmentKind::MarketFace:
                arr.push_back({
                    {"type", "market_face"},
                    {"data", {
                        {"emoji_package_id", s.packageId},
                        {"emoji_id", s.fileId},
                        {"key", s.key},
                        {"summary", s.summary},
                        {"url", s.url},
                    }},
                });
                break;
            case protocol::SegmentKind::LightApp:
                arr.push_back({{"type", "light_app"}, {"data", {{"app_name", ""}, {"json_payload", s.appPayload}}}});
                break;
            default:
                arr.push_back({{"type", "text"}, {"data", {{"text", s.text}}}});
                break;
        }
    }
    return arr;
}

nlohmann::json toMilkyIncomingMessage(const protocol::BotMessage& msg) {
    const std::string scene =
        msg.chatType == protocol::ChatType::Group ? "group"
        : (msg.chatType == protocol::ChatType::Temp ? "temp" : "friend");
    const uint64_t seq =
        msg.chatType == protocol::ChatType::Group ? msg.sequence : msg.clientSequence;
    return {
        {"message_scene", scene},
        {"peer_id", msg.peerUin},
        {"message_seq", seq},
        {"sender_id", msg.senderUin},
        {"time", msg.timestamp},
        {"segments", toMilkySegments(msg.segments)},
    };
}

std::optional<MilkyEvent> toMilkyNotice(const protocol::PushEvent& notice) {
    if (const auto* gr = std::get_if<protocol::GroupRecallNotice>(&notice)) {
        return MilkyEvent{"message_recall", {
            {"message_scene", "group"},
            {"peer_id", gr->groupUin},
            {"message_seq", gr->sequence},
            {"sender_id", gr->authorUin},
            {"operator_id", gr->operatorUin},
        }};
    } else if (const auto* fr = std::get_if<protocol::FriendRecallNotice>(&notice)) {
        return MilkyEvent{"message_recall", {
            {"message_scene", "friend"},
            {"peer_id", fr->fromUin},
            {"message_seq", fr->sequence},
            {"sender_id", fr->fromUin},
            {"operator_id", fr->fromUin},
        }};
    } else if (const auto* nudge = std::get_if<protocol::GroupNudgeNotice>(&notice)) {
        return MilkyEvent{"group_nudge", {
            {"group_id", nudge->groupUin},
            {"sender_id", nudge->operatorUin},
            {"receiver_id", nudge->targetUin},
            {"display_action", nudge->action},
            {"display_suffix", nudge->suffix},
        }};
    } else if (const auto* react = std::get_if<protocol::GroupReactionNotice>(&notice)) {
        return MilkyEvent{"group_message_reaction", {
            {"group_id", react->groupUin},
            {"user_id", react->operatorUin},
            {"message_seq", react->sequence},
            {"face_id", react->code},
            {"is_add", react->isAdd},
        }};
    } else if (const auto* mc = std::get_if<protocol::GroupMemberChangeNotice>(&notice)) {
        return MilkyEvent{mc->isIncrease ? "group_member_increase" : "group_member_decrease", {
            {"group_id", mc->groupUin},
            {"user_id", mc->memberUin},
            {"operator_id", mc->operatorUin},
        }};
    }
    return std::nullopt;
}

std::optional<MilkyEvent> toMilkyRequest(const protocol::PushEvent& req) {
    if (const auto* fr = std::get_if<protocol::FriendRequestNotice>(&req)) {
        return MilkyEvent{"friend_request", {
            {"initiator_id", fr->sourceUin},
            {"initiator_uid", fr->sourceUid},
            {"comment", fr->message},
            {"via", fr->source},
        }};
    } else if (const auto* jr = std::get_if<protocol::GroupJoinRequestNotice>(&req)) {
        return MilkyEvent{"group_join_request", {
            {"group_id", jr->groupUin},
            {"initiator_id", jr->targetUin},
            {"comment", jr->comment},
        }};
    }
    return std::nullopt;
}

std::string encodeMilkyEvent(int64_t time, uint64_t selfId, std::string_view eventType,
                             nlohmann::json data) {
    return nlohmann::json{
        {"time", time},
        {"self_id", selfId},
        {"event_type", std::string(eventType)},
        {"data", std::move(data)},
    }.dump();
}

} // namespace deepsuki::qqnt::milky::detail
