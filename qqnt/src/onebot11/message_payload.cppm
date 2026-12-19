module;
#include <string_view>
#include <vector>
#include <nlohmann/json_fwd.hpp>

export module deepsuki.qqnt.onebot11.message_payload;
import deepsuki.qqnt.protocol.message_types;

export namespace deepsuki::qqnt::onebot11 {

nlohmann::json buildMessagePayloadJson(
    const std::vector<protocol::MessageSegment>& segments,
    std::string_view postFormat);

} // namespace deepsuki::qqnt::onebot11
