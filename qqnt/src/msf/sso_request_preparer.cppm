module;
#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>

export module deepsuki.qqnt.msf.sso_request_preparer;
import std;
import deepsuki.qqnt.sign.whitelist;
import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.msf.sso_types;

export namespace deepsuki::qqnt::msf::detail {

struct PreparedSsoRequest {
    std::int32_t sequence{0};
    std::chrono::milliseconds timeout{};
    bool oneWay{false};
    bool needsSign{false};
};

// Validates immutable request policy and allocates the wire sequence. It does
// not mutate pending state; the transport remains the owner of registration,
// cancellation and callback lifetime.
class SsoRequestPreparer {
public:
    explicit SsoRequestPreparer(const SsoTransportConfig& config) : config_(config) {}

    std::expected<PreparedSsoRequest, SsoError> prepare(
        const SsoRequestOptions& options, bool connected, bool hasCredentials, bool oneWay,
        const std::function<std::int32_t()>& allocateSequence,
        const std::function<bool(std::int32_t)>& sequenceInUse) const;

private:
    const SsoTransportConfig& config_;
};

} // namespace deepsuki::qqnt::msf::detail


namespace deepsuki::qqnt::msf::detail {

std::expected<PreparedSsoRequest, SsoError> SsoRequestPreparer::prepare(
    const SsoRequestOptions& options, bool connected, bool hasCredentials, bool oneWay,
    const std::function<std::int32_t()>& allocateSequence,
    const std::function<bool(std::int32_t)>& sequenceInUse) const {
    if (options.command.empty()) {
        return std::unexpected(SsoError{SsoError::Kind::InvalidRequest, "sso: empty command"});
    }
    if (!connected) {
        return std::unexpected(SsoError{SsoError::Kind::NotConnected,
                                        "sso: MSF transport not connected"});
    }
    if (options.encrypt == codec::EncryptType::D2Key && !hasCredentials) {
        return std::unexpected(SsoError{SsoError::Kind::MissingCredentials,
                                        "sso: credentials required for D2Key request"});
    }

    PreparedSsoRequest prepared;
    prepared.oneWay = oneWay;
    prepared.sequence = options.explicitSequence.value_or(allocateSequence());
    if (!oneWay && sequenceInUse(prepared.sequence)) {
        return std::unexpected(SsoError{SsoError::Kind::InvalidRequest,
                                        "sso: duplicate in-flight sequence"});
    }
    prepared.timeout = options.timeout.count() > 0 ? options.timeout : config_.defaultRequestTimeout;
    prepared.needsSign = options.signIfWhitelisted &&
                         sign::isWhitelistedCommand(options.command) &&
                         !config_.signUrl.empty();
    return prepared;
}

} // namespace deepsuki::qqnt::msf::detail
