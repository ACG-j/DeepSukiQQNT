module;
#include <cstdint>
#include <expected>
#include <functional>
#include <string>
#include <vector>
#include <nlohmann/json_fwd.hpp>

export module deepsuki.qqnt.onebot11.config;

export namespace deepsuki::qqnt::onebot11 {

struct OneBot11Config {
    std::string host{"127.0.0.1"};
    uint16_t httpPort{5700};
    uint16_t wsPort{6700};
    bool sharePort{false};  // When true (or wsPort == httpPort && httpPort != 0), HTTP and Forward WS share one listener
    bool enableHttp{true};
    bool enableWs{true};

    std::string accessToken;
    std::string postFormat{"array"};  // "array" or "string"
    uint32_t heartbeatIntervalMs{30000};
    bool enableHeartbeats{true};

    std::vector<std::string> httpPostUrls;
    std::string webhookSecret;
    std::vector<std::string> reverseWsUrls;
    uint32_t reverseWsReconnectMs{5000};

    // Messages sent by this account are not reported unless an endpoint opts in.
    bool reportSelfMessage{false};

    // Optional isolated management listener. Requires a non-empty access token.
    bool managementOnly{false};
    std::function<std::expected<nlohmann::json, std::string>(
        const std::string&, const nlohmann::json&)> managementHandler;
};

struct EndpointConfig {
    std::string name;
    std::string type;
    OneBot11Config server;
};

[[nodiscard]] std::expected<std::vector<EndpointConfig>, std::string>
parseEndpoints(const nlohmann::json& onebot);

} // namespace deepsuki::qqnt::onebot11
