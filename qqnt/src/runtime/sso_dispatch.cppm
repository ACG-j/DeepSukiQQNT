module;
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

export module deepsuki.qqnt.runtime.sso_dispatch;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.session.bot_session;

namespace deepsuki::qqnt::runtime::detail {

export msf::SsoRequestOptions makeDefaultSsoOptions(std::string command, std::vector<std::uint8_t> payload);

template <typename Fn>
bool hasCallback(const Fn& fn) noexcept {
    if constexpr (requires { static_cast<bool>(fn); }) {
        return static_cast<bool>(fn);
    } else {
        return true;
    }
}

export template <typename CallbackFn, typename ParserFn>
void dispatchTypedSso(
    const std::shared_ptr<session::BotSession>& session,
    std::string command,
    std::vector<std::uint8_t> payload,
    ParserFn&& parser,
    CallbackFn&& callback) {
    if (!session || !session->isOnline()) {
        if (hasCallback(callback)) {
            callback(std::unexpected(std::string("BotSession is not online")));
        }
        return;
    }

    session->sendSsoRequest(
        makeDefaultSsoOptions(std::move(command), std::move(payload)),
        [parser = std::forward<ParserFn>(parser), callback = std::forward<CallbackFn>(callback)](
            std::expected<codec::SsoResponse, msf::SsoError> resp) mutable {
            if (!hasCallback(callback)) {
                return;
            }
            if (!resp.has_value()) {
                callback(std::unexpected(resp.error().message));
                return;
            }
            if (resp->retcode != 0) {
                callback(std::unexpected(
                    "SSO command " + resp->command + " failed with retcode " +
                    std::to_string(resp->retcode) +
                    (resp->extra.empty() ? "" : ": " + resp->extra)));
                return;
            }
            callback(parser(resp->payload));
        });
}

}  // namespace deepsuki::qqnt::runtime::detail
