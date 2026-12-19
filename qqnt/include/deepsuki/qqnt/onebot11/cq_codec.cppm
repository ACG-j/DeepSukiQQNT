module;
#include <expected>
#include <string>
#include <string_view>
#include <vector>
#include <nlohmann/json_fwd.hpp>

export module deepsuki.qqnt.onebot11.cq_codec;
import deepsuki.qqnt.protocol.message_types;

export namespace deepsuki::qqnt::onebot11 {

[[nodiscard]] std::string escapeCqText(std::string_view text);
[[nodiscard]] std::string escapeCqParam(std::string_view value);
[[nodiscard]] std::string unescapeCq(std::string_view text);

[[nodiscard]] std::vector<protocol::MessageSegment> parseCqString(
    std::string_view input,
    bool autoEscape = false);

[[nodiscard]] std::expected<std::vector<protocol::MessageSegment>, std::string> parseMessageJson(
    const nlohmann::json& messageValue,
    bool autoEscape = false);

[[nodiscard]] nlohmann::json segmentsToJsonArray(
    const std::vector<protocol::MessageSegment>& segments);

[[nodiscard]] std::string segmentsToCqString(
    const std::vector<protocol::MessageSegment>& segments);

}  // namespace deepsuki::qqnt::onebot11
