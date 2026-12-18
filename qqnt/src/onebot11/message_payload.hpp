#pragma once

#include "deepsuki/qqnt/onebot11/cq_codec.hpp"

#include <string_view>

namespace deepsuki::qqnt::onebot11 {

inline nlohmann::json buildMessagePayloadJson(
    const std::vector<protocol::MessageSegment>& segments,
    std::string_view postFormat) {
    if (postFormat == "string") {
        return segmentsToCqString(segments);
    }
    return segmentsToJsonArray(segments);
}

} // namespace deepsuki::qqnt::onebot11
