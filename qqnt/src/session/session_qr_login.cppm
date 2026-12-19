module;
#include <trantor/net/EventLoop.h>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

export module deepsuki.qqnt.session.session_qr_login;
import deepsuki.qqnt.wtlogin.trans_emp;
import deepsuki.qqnt.session.bot_session_types;
import deepsuki.qqnt.session.session_epoch;
import deepsuki.qqnt.session.session_state;
import deepsuki.qqnt.session.session_transport;
import deepsuki.qqnt.session.session_channel;
import deepsuki.qqnt.session.session_registration;

export namespace deepsuki::qqnt::session::detail {

// Owns the QR attempt's ephemeral secrets and polling/deadline timers. The
// lifecycle invalidates its epoch before cancelling; the flow is mutated only
// through SessionState and the transport request slot is shared with register.
class SessionQrLogin {
public:
    SessionQrLogin(trantor::EventLoop* loop, const BotSessionConfig& config,
                   BotSessionCallbacks& callbacks, const SessionEpoch& epoch, SessionState& state,
                   SessionTransport& transport, LoginRequestSlot& request, SessionChannel& channel,
                   SessionRegistration& registration);
    ~SessionQrLogin();

    void requestQrCode(std::uint64_t gen);
    void failLogin(int retcode, std::string message, bool markFlowFailed);
    void stopLoginTimers();
    void clearEphemeral() noexcept;

private:
    struct SensitiveAttempt {
        wtlogin::TransEmp31Request req;
        std::vector<std::uint8_t> qrSessionSig;
        ~SensitiveAttempt();
    };

    void reportFailure(int retcode, std::string message);
    void finishTerminalPoll(std::string message);
    void stopTimer(std::optional<trantor::TimerId>& timer);
    void armDeadlineWatchdog(std::uint64_t gen);
    void scheduleNextPoll(std::uint64_t gen);
    void executePoll(std::uint64_t gen);
    void exchangeTickets(std::uint64_t gen, const wtlogin::QrPollResult& result);
    trantor::EventLoop* loop;
    const BotSessionConfig& config;
    BotSessionCallbacks& callbacks;
    const SessionEpoch& epoch;
    SessionState& state;
    SessionTransport& transport;
    LoginRequestSlot& request;
    SessionChannel& channel;
    SessionRegistration& registration;
    std::unique_ptr<SensitiveAttempt> attempt;
    std::optional<trantor::TimerId> pollTimer;
    std::optional<trantor::TimerId> deadlineTimer;
};

} // namespace deepsuki::qqnt::session::detail
