module;
#include <expected>
#include <string>

export module deepsuki.qqnt.onebot11.cq_segment_parser;

import nlohmann.json;

import deepsuki.qqnt.protocol.message_types;

export namespace deepsuki::qqnt::onebot11::detail {

[[nodiscard]] std::expected<protocol::MessageSegment, std::string> parseOneSegmentObject(
    const nlohmann::json& item);

}  // namespace deepsuki::qqnt::onebot11::detail
