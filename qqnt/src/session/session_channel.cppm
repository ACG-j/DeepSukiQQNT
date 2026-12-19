module;
#include <trantor/net/EventLoop.h>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_set>
#include <vector>

export module deepsuki.qqnt.session.session_channel;
import deepsuki.qqnt.sign.qsign_types;
import deepsuki.qqnt.session.bot_session_types;
import deepsuki.qqnt.session.session_epoch;
import deepsuki.qqnt.session.session_state;
import deepsuki.qqnt.session.session_transport;

export namespace deepsuki::qqnt::session::detail {

// Owns the security channel relay, pending authenticated batches and poll timer.
// A registration continuation waits only for the relay to drain, not for login.
class SessionChannel {
public:
    using Completion = std::function<void()>;
    SessionChannel(trantor::EventLoop* loop, const BotSessionConfig& config,
                   BotSessionCallbacks& callbacks, const SessionEpoch& epoch,
                   const SessionState& state, const SessionTransport& transport)
        : loop(loop), config(config), callbacks(callbacks), epoch(epoch), state(state), transport(transport) {}

    void relayChannelRequests(std::uint64_t gen, std::vector<sign::SecurityChannelRequest> requests);
    void syncSecurityChannelThen(std::uint64_t gen, std::string uinOverride, Completion onDone);
    void startChannelPoll(std::uint64_t gen);
    void stopChannelPoll();
    void relayAuthenticatedRequests(std::uint64_t gen);
    using RequestsDrained = std::function<void(std::uint64_t)>;
    bool waitForRequests(RequestsDrained resume);
    void clearDeferred() { deferredAuthenticatedChannelRequests.clear(); }
    void forgetActive() { activeChannelRequestIds.clear(); }
    void resetSupport() { channelSupported = true; }

private:
    void notifyRequestsDrained(std::uint64_t gen);
    void diagnostic(std::string level, std::string message);
    trantor::EventLoop* loop;
    const BotSessionConfig& config;
    BotSessionCallbacks& callbacks;
    const SessionEpoch& epoch;
    const SessionState& state;
    const SessionTransport& transport;
    bool channelSupported{true};
    bool hasChannelPollTimer{false};
    trantor::TimerId channelPollTimer{0};
    bool channelPollPending{false};
    bool channelPollFailed{false};
    std::unordered_set<std::uint64_t> activeChannelRequestIds;
    std::vector<sign::SecurityChannelRequest> deferredAuthenticatedChannelRequests;
    RequestsDrained requestsDrained;
};

} // namespace deepsuki::qqnt::session::detail
