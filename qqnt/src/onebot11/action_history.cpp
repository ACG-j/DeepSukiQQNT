module;
#include <atomic>
#include <cstdint>
#include <nlohmann/json.hpp>

module deepsuki.qqnt.onebot11.action_history;
import std;
import deepsuki.qqnt.onebot11.action_params;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.onebot11.cq_codec;
import deepsuki.qqnt.onebot11.message_payload;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.message_id_store;

namespace deepsuki::qqnt::onebot11 {

GroupHistoryActions::GroupHistoryActions(
    std::shared_ptr<runtime::BotClient> client,
    std::string postFormat)
    : client_(std::move(client)), postFormat_(std::move(postFormat)) {}

void GroupHistoryActions::cancel() {
    ++epoch_;  // Stop invalidates pending results, even after restart.
}

void GroupHistoryActions::getGroupHistory(
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    if (groupId == 0) {
        finish(errResp(10002, "Missing or invalid 'group_id'"));
        return;
    }
    const uint64_t endSeq = getJsonU64(params, "message_seq", 0);
    const uint64_t count = std::min<uint64_t>(std::max<uint64_t>(getJsonU64(params, "count", 20), 1), 100);
    const uint64_t startSeq = (endSeq >= count) ? (endSeq - count + 1) : 1;
    client_->getGroupHistory(
        groupId,
        startSeq,
        endSeq > 0 ? endSeq : 20,
        [weak = weak_from_this(), epoch = epoch_.load(), finish = std::move(finish)](
            std::expected<std::vector<protocol::BotMessage>, std::string> res) {
            // Native callers also invoke actions without starting a listener.
            // Epoch comparison cancels old requests without rejecting this mode.
            auto self = weak.lock();
            if (!self || self->epoch_.load() != epoch) {
                finish(errResp(10003, "History request cancelled"));
                return;
            }
            if (!res.has_value()) {
                finish(errResp(10003, res.error()));
                return;
            }
            nlohmann::json arr = nlohmann::json::array();
            for (const auto& msg : *res) {
                const auto storedId = self->client_->messageStore().findIdBySeq(
                    msg.chatType, msg.peerUin, msg.sequence);
                arr.push_back({
                    {"time", static_cast<int64_t>(msg.timestamp)},
                    {"message_type", "group"},
                    {"message_id", storedId.value_or(static_cast<int64_t>(msg.sequence))},
                    {"real_id", msg.sequence},
                    {"group_id", msg.peerUin},
                    {"user_id", msg.senderUin},
                    {"sender", {{"user_id", msg.senderUin}, {"nickname", msg.senderName}, {"card", msg.senderCard}}},
                    {"message", buildMessagePayloadJson(msg.segments, self->postFormat_)},
                    {"raw_message", segmentsToCqString(msg.segments)},
                });
            }
            finish(okResp({{"messages", std::move(arr)}}));
        });
}

void getFriendHistory(
    runtime::BotClient& client,
    const nlohmann::json& params,
    const std::string& postFormat,
    ActionCompletion finish) {
    const uint64_t userId = getJsonU64(params, "user_id");
    const uint32_t count = static_cast<uint32_t>(getJsonU64(params, "count") == 0 ? 20 : getJsonU64(params, "count"));
    if (userId == 0) { finish(errResp(10002, "Missing 'user_id'")); return; }
    client.getRoamHistory(userId, static_cast<uint32_t>(std::time(nullptr)), count,
        [finish = std::move(finish), format = postFormat](auto res) {
            if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
            nlohmann::json messages = nlohmann::json::array();
            for (const auto& msg : *res) {
                messages.push_back({
                    {"message_id", msg.sequence},
                    {"real_id", msg.sequence},
                    {"time", msg.timestamp},
                    {"sender", {{"user_id", msg.senderUin}, {"nickname", msg.senderName}}},
                    {"message", buildMessagePayloadJson(msg.segments, format)},
                });
            }
            finish(okResp({{"messages", std::move(messages)}}));
        });
}

} // namespace deepsuki::qqnt::onebot11
