module;
#include <cstddef>

module deepsuki.qqnt.onebot11.cq_codec;
import std;
import nlohmann.json;
import deepsuki.qqnt.onebot11.cq_segment_parser;
import deepsuki.qqnt.protocol.message_types;

namespace deepsuki::qqnt::onebot11 {
namespace {

nlohmann::json segmentToJson(const protocol::MessageSegment& seg) {
    switch (seg.kind) {
        case protocol::SegmentKind::Text:
            return {{"type", "text"}, {"data", {{"text", seg.text}}}};
        case protocol::SegmentKind::Mention:
            if (seg.mentionAll) {
                return {{"type", "at"}, {"data", {{"qq", "all"}}}};
            }
            return {{"type", "at"}, {"data", {{"qq", std::to_string(seg.targetUin)}}}};
        case protocol::SegmentKind::Face: {
            nlohmann::json data = {{"id", std::to_string(seg.faceId)}};
            if (seg.isEmojiFace) {
                data["raw_type"] = seg.isLargeFace ? "big_emoji" : "small_emoji";
            }
            return {{"type", "face"}, {"data", std::move(data)}};
        }
        case protocol::SegmentKind::Reply:
            return {{"type", "reply"}, {"data", {{"id", std::to_string(seg.replySeq)}}}};
        case protocol::SegmentKind::Image: {
            nlohmann::json data = nlohmann::json::object();
            if (!seg.fileId.empty()) {
                data["file"] = seg.fileId;
            }
            if (!seg.url.empty()) {
                data["url"] = seg.url;
            }
            if (!seg.summary.empty()) {
                data["summary"] = seg.summary;
            }
            if (seg.subType != 0) {
                data["subType"] = seg.subType;
            }
            if (seg.isFlash) {
                data["is_flash"] = true;
                data["sub_type"] = "flash";
            }
            return {{"type", "image"}, {"data", std::move(data)}};
        }
        case protocol::SegmentKind::Record: {
            nlohmann::json data = nlohmann::json::object();
            if (!seg.fileId.empty()) {
                data["file"] = seg.fileId;
            }
            if (!seg.url.empty()) {
                data["url"] = seg.url;
            }
            return {{"type", "record"}, {"data", std::move(data)}};
        }
        case protocol::SegmentKind::Video: {
            nlohmann::json data = nlohmann::json::object();
            if (!seg.fileId.empty()) {
                data["file"] = seg.fileId;
            }
            if (!seg.url.empty()) {
                data["url"] = seg.url;
            }
            return {{"type", "video"}, {"data", std::move(data)}};
        }
        case protocol::SegmentKind::File: {
            nlohmann::json data = nlohmann::json::object();
            if (!seg.fileId.empty()) {
                data["file"] = seg.fileId;
            }
            if (!seg.fileName.empty()) {
                data["name"] = seg.fileName;
            }
            if (seg.fileSize != 0) {
                data["file_size"] = std::to_string(seg.fileSize);
            }
            if (!seg.fileHash.empty()) {
                data["file_hash"] = seg.fileHash;
            }
            if (seg.busiType != 0) {
                data["busid"] = seg.busiType;
            }
            return {{"type", "file"}, {"data", std::move(data)}};
        }
        case protocol::SegmentKind::MarketFace:
            return {
                {"type", "mface"},
                {"data",
                 {{"summary", seg.summary},
                  {"emoji_id", seg.fileId},
                  {"emoji_package_id", seg.packageId},
                  {"key", seg.key}}},
            };
        case protocol::SegmentKind::LightApp:
            return {{"type", "json"}, {"data", {{"data", seg.appPayload}}}};
        case protocol::SegmentKind::Poke:
            return {
                {"type", "poke"},
                {"data", {{"type", std::to_string(seg.busiType)}, {"id", std::to_string(seg.subType)}}},
            };
        case protocol::SegmentKind::Dice: {
            nlohmann::json data = nlohmann::json::object();
            if (seg.subType != 0) data["result"] = std::to_string(seg.subType);
            return {{"type", "dice"}, {"data", std::move(data)}};
        }
        case protocol::SegmentKind::Rps: {
            nlohmann::json data = nlohmann::json::object();
            if (seg.subType != 0) data["result"] = std::to_string(seg.subType);
            return {{"type", "rps"}, {"data", std::move(data)}};
        }
        default:
            return {{"type", "text"}, {"data", {{"text", seg.text}}}};
    }
}

std::string buildCqTag(
    std::string_view type,
    std::initializer_list<std::pair<std::string_view, std::string_view>> params) {
    std::string out = "[CQ:";
    out.append(type);
    for (const auto& [k, v] : params) {
        if (v.empty()) {
            continue;
        }
        out.push_back(',');
        out.append(k);
        out.push_back('=');
        out.append(escapeCqParam(v));
    }
    out.push_back(']');
    return out;
}

}  // namespace

std::string escapeCqText(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        switch (c) {
            case '&':
                out.append("&amp;");
                break;
            case '[':
                out.append("&#91;");
                break;
            case ']':
                out.append("&#93;");
                break;
            default:
                out.push_back(c);
                break;
        }
    }
    return out;
}

std::string escapeCqParam(std::string_view value) {
    std::string out;
    out.reserve(value.size());
    for (char c : value) {
        switch (c) {
            case '&':
                out.append("&amp;");
                break;
            case '[':
                out.append("&#91;");
                break;
            case ']':
                out.append("&#93;");
                break;
            case ',':
                out.append("&#44;");
                break;
            default:
                out.push_back(c);
                break;
        }
    }
    return out;
}

std::string unescapeCq(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size();) {
        if (text.substr(i, 5) == "&amp;") {
            out.push_back('&');
            i += 5;
        } else if (text.substr(i, 5) == "&#91;") {
            out.push_back('[');
            i += 5;
        } else if (text.substr(i, 5) == "&#93;") {
            out.push_back(']');
            i += 5;
        } else if (text.substr(i, 5) == "&#44;") {
            out.push_back(',');
            i += 5;
        } else {
            out.push_back(text[i++]);
        }
    }
    return out;
}

std::vector<protocol::MessageSegment> parseCqString(std::string_view input, bool autoEscape) {
    if (autoEscape) {
        if (input.empty()) {
            return {};
        }
        return {protocol::MessageSegment::makeText(std::string(input))};
    }

    std::vector<protocol::MessageSegment> out;
    size_t pos = 0;
    while (pos < input.size()) {
        const size_t start = input.find("[CQ:", pos);
        if (start == std::string_view::npos) {
            if (pos < input.size()) {
                out.push_back(protocol::MessageSegment::makeText(unescapeCq(input.substr(pos))));
            }
            break;
        }

        if (start > pos) {
            out.push_back(
                protocol::MessageSegment::makeText(unescapeCq(input.substr(pos, start - pos))));
        }

        const size_t end = input.find(']', start);
        if (end == std::string_view::npos) {
            out.push_back(protocol::MessageSegment::makeText(unescapeCq(input.substr(start))));
            break;
        }

        const std::string_view inside = input.substr(start + 4, end - (start + 4));
        const size_t firstComma = inside.find(',');
        const std::string_view type =
            (firstComma == std::string_view::npos) ? inside : inside.substr(0, firstComma);

        nlohmann::json data = nlohmann::json::object();
        if (firstComma != std::string_view::npos) {
            size_t kvPos = firstComma + 1;
            while (kvPos < inside.size()) {
                const size_t nextComma = inside.find(',', kvPos);
                const std::string_view token =
                    (nextComma == std::string_view::npos)
                        ? inside.substr(kvPos)
                        : inside.substr(kvPos, nextComma - kvPos);
                const size_t eq = token.find('=');
                if (eq != std::string_view::npos) {
                    const std::string key(token.substr(0, eq));
                    const std::string val = unescapeCq(token.substr(eq + 1));
                    data[key] = val;
                }
                if (nextComma == std::string_view::npos) {
                    break;
                }
                kvPos = nextComma + 1;
            }
        }

        nlohmann::json segObj = {{"type", std::string(type)}, {"data", std::move(data)}};
        auto parsed = detail::parseOneSegmentObject(segObj);
        if (parsed.has_value()) {
            out.push_back(std::move(*parsed));
        } else {
            out.push_back(protocol::MessageSegment::makeText(std::string(input.substr(start, end - start + 1))));
        }
        pos = end + 1;
    }

    return out;
}

std::expected<std::vector<protocol::MessageSegment>, std::string> parseMessageJson(
    const nlohmann::json& messageValue,
    bool autoEscape) {
    if (messageValue.is_string()) {
        return parseCqString(messageValue.get<std::string>(), autoEscape);
    }
    if (messageValue.is_object()) {
        auto seg = detail::parseOneSegmentObject(messageValue);
        if (!seg.has_value()) {
            return std::unexpected(seg.error());
        }
        return std::vector<protocol::MessageSegment>{std::move(*seg)};
    }
    if (messageValue.is_array()) {
        std::vector<protocol::MessageSegment> out;
        out.reserve(messageValue.size());
        for (const auto& item : messageValue) {
            if (item.is_string()) {
                auto parsed = parseCqString(item.get<std::string>(), autoEscape);
                out.insert(
                    out.end(),
                    std::make_move_iterator(parsed.begin()),
                    std::make_move_iterator(parsed.end()));
                continue;
            }
            auto seg = detail::parseOneSegmentObject(item);
            if (!seg.has_value()) {
                return std::unexpected(seg.error());
            }
            out.push_back(std::move(*seg));
        }
        return out;
    }
    return std::unexpected(std::string("'message' must be a string, segment object, or array"));
}

nlohmann::json segmentsToJsonArray(const std::vector<protocol::MessageSegment>& segments) {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& seg : segments) {
        arr.push_back(segmentToJson(seg));
    }
    return arr;
}

std::string segmentsToCqString(const std::vector<protocol::MessageSegment>& segments) {
    std::string out;
    for (const auto& seg : segments) {
        switch (seg.kind) {
            case protocol::SegmentKind::Text:
                out.append(escapeCqText(seg.text));
                break;
            case protocol::SegmentKind::Mention: {
                const std::string qq = seg.mentionAll ? "all" : std::to_string(seg.targetUin);
                out.append(buildCqTag("at", {{"qq", qq}}));
                break;
            }
            case protocol::SegmentKind::Face: {
                const std::string id = std::to_string(seg.faceId);
                out.append(buildCqTag("face", {{"id", id}}));
                break;
            }
            case protocol::SegmentKind::Reply: {
                const std::string id = std::to_string(seg.replySeq);
                out.append(buildCqTag("reply", {{"id", id}}));
                break;
            }
            case protocol::SegmentKind::Image:
                out.append(buildCqTag(
                    "image",
                    {{"file", seg.fileId},
                     {"url", seg.url},
                     {"summary", seg.summary},
                     {"sub_type", seg.isFlash ? "flash" : ""}}));
                break;
            case protocol::SegmentKind::Record:
                out.append(buildCqTag("record", {{"file", seg.fileId}, {"url", seg.url}}));
                break;
            case protocol::SegmentKind::Video:
                out.append(buildCqTag("video", {{"file", seg.fileId}, {"url", seg.url}}));
                break;
            case protocol::SegmentKind::File:
                out.append(buildCqTag("file", {{"file", seg.fileId}, {"name", seg.fileName}}));
                break;
            case protocol::SegmentKind::MarketFace:
                out.append(buildCqTag("mface", {{"summary", seg.summary}, {"emoji_id", seg.fileId}, {"key", seg.key}}));
                break;
            case protocol::SegmentKind::LightApp:
                out.append(buildCqTag("json", {{"data", seg.appPayload}}));
                break;
            case protocol::SegmentKind::Poke:
                out.append(buildCqTag(
                    "poke",
                    {{"type", std::to_string(seg.busiType)}, {"id", std::to_string(seg.subType)}}));
                break;
            case protocol::SegmentKind::Dice:
                out.append(buildCqTag(
                    "dice",
                    {{"result", seg.subType != 0 ? std::to_string(seg.subType) : ""}}));
                break;
            case protocol::SegmentKind::Rps:
                out.append(buildCqTag(
                    "rps",
                    {{"result", seg.subType != 0 ? std::to_string(seg.subType) : ""}}));
                break;
            default:
                out.append(escapeCqText(seg.text));
                break;
        }
    }
    return out;
}

}  // namespace deepsuki::qqnt::onebot11
