module;
#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>
#include <array>
#include <optional>

export module deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.msf.msf_options;
import deepsuki.qqnt.platform.profile;
import deepsuki.qqnt.sign.qsign_types;

export namespace deepsuki::qqnt::msf {

struct SsoTransportConfig {
    MsfOptions msf;
    std::string signUrl{std::string(platform::kDefaultQSignUrl)};
    std::string signApiKey;
    platform::ClientProfile profile;
    std::array<std::uint8_t, 16> guid{};
    std::chrono::milliseconds signTimeout{std::chrono::seconds{15}};
    std::chrono::milliseconds defaultRequestTimeout{std::chrono::seconds{15}};
    std::chrono::milliseconds heartbeatInterval{std::chrono::seconds{10}};
    std::chrono::milliseconds heartbeatTimeout{std::chrono::seconds{8}};
};

struct SsoRequestOptions {
    std::string command;
    std::vector<std::uint8_t> payload;
    codec::ServiceProtocol protocol{codec::ServiceProtocol::Protocol12};
    codec::EncryptType encrypt{codec::EncryptType::D2Key};
    std::chrono::milliseconds timeout{std::chrono::milliseconds::zero()}; // <= 0 uses config default
    bool signIfWhitelisted{true};
    std::optional<std::int32_t> explicitSequence;
};

struct SsoError {
    enum class Kind {
        NotConnected,
        InvalidRequest,
        MissingCredentials,
        Signing,
        Transport,
        Timeout,
        Cancelled,
        Decode,
    };

    Kind kind{Kind::Transport};
    std::string message;
};

using SsoRequestId = std::uint64_t;
using SsoConnectCallback = std::function<void(std::string error)>;
using SsoResponseCallback = std::function<void(std::expected<codec::SsoResponse, SsoError>)>;
using SsoPushCallback = std::function<void(codec::SsoResponse)>;
using SsoDisconnectCallback = std::function<void(std::string reason)>;
using SsoChannelRequestsCallback = std::function<void(std::vector<sign::SecurityChannelRequest>)>;

} // namespace deepsuki::qqnt::msf
