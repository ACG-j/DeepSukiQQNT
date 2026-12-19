module;
#include <nlohmann/json.hpp>

module deepsuki.qqnt.onebot11.action_response;
import std;

namespace deepsuki::qqnt::onebot11 {

ActionCompletion::ActionCompletion(std::function<void(nlohmann::json)> callback)
    : callback_(std::move(callback)) {}

void ActionCompletion::operator()(nlohmann::json response) const {
    if (callback_) {
        callback_(std::move(response));
    }
}

nlohmann::json okResp(nlohmann::json data) {
    return {
        {"status", "ok"},
        {"retcode", 0},
        {"data", std::move(data)},
    };
}

nlohmann::json errResp(
    int retcode,
    std::string message) {
    return {
        {"status", "failed"},
        {"retcode", retcode},
        {"data", nullptr},
        {"message", message},
        {"wording", std::move(message)},
    };
}

} // namespace deepsuki::qqnt::onebot11
