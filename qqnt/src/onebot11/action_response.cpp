#include "action_response.hpp"

namespace deepsuki::qqnt::onebot11 {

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
