#pragma once

#include "deepsuki/qqnt/json.hpp"

#include <functional>
#include <string>
#include <utility>

namespace deepsuki::qqnt::onebot11 {

nlohmann::json okResp(nlohmann::json data);
nlohmann::json errResp(int retcode, std::string message);

// Owns the reply callback when an action hands completion to the runtime.
class ActionCompletion {
public:
    explicit ActionCompletion(std::function<void(nlohmann::json)> callback)
        : callback_(std::move(callback)) {}

    void operator()(nlohmann::json response) const {
        if (callback_) {
            callback_(std::move(response));
        }
    }

private:
    std::function<void(nlohmann::json)> callback_;
};

} // namespace deepsuki::qqnt::onebot11
