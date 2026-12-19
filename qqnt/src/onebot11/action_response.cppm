module;
#include <functional>
#include <string>
#include <nlohmann/json_fwd.hpp>

export module deepsuki.qqnt.onebot11.action_response;

export namespace deepsuki::qqnt::onebot11 {

nlohmann::json okResp(nlohmann::json data);
nlohmann::json errResp(int retcode, std::string message);

// Owns the reply callback when an action hands completion to the runtime.
class ActionCompletion {
public:
    explicit ActionCompletion(std::function<void(nlohmann::json)> callback);
    void operator()(nlohmann::json response) const;

private:
    std::function<void(nlohmann::json)> callback_;
};

} // namespace deepsuki::qqnt::onebot11
