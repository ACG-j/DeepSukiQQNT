module;
#include <nlohmann/json.hpp>

module deepsuki.qqnt.onebot11.message_payload;
import std;
import deepsuki.qqnt.onebot11.cq_codec;
import deepsuki.qqnt.protocol.message_types;

namespace deepsuki::qqnt::onebot11 {

nlohmann::json buildMessagePayloadJson(
    const std::vector<protocol::MessageSegment>& segments,
    std::string_view postFormat) {
    if (postFormat == "string") {
        return segmentsToCqString(segments);
    }
    return segmentsToJsonArray(segments);
}

} // namespace deepsuki::qqnt::onebot11
