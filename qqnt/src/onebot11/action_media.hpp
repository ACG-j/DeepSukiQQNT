#pragma once

#include "action_response.hpp"

namespace deepsuki::qqnt::runtime {
class BotClient;
}

namespace deepsuki::qqnt::onebot11 {

void canSendMedia(
    ActionCompletion finish);

void getImage(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getRKeys(
    runtime::BotClient& client,
    ActionCompletion finish);

void ocrImage(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

} // namespace deepsuki::qqnt::onebot11
