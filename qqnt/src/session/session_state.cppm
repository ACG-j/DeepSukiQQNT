module;
#include <atomic>
#include <cstdint>
#include <expected>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <utility>

export module deepsuki.qqnt.session.session_state;
import deepsuki.qqnt.session.bot_session_types;
import deepsuki.qqnt.session.qr_login_flow;
import deepsuki.qqnt.session.session_store;
import deepsuki.qqnt.wtlogin.login_reply;
import deepsuki.qqnt.wtlogin.trans_emp;

export namespace deepsuki::qqnt::session::detail {

// Owns the flow and credential store on the loop, plus the public read snapshot.
// A transition and its publication are separate: lifecycle/QR code must finish
// the associated cleanup or install transport credentials before observers run.
class SessionState {
public:
    explicit SessionState(BotSessionCallbacks& callbacks) : callbacks_(callbacks) {}

    QrLoginState state() const noexcept { return flow_.state(); }
    const SessionStore& store() const noexcept { return store_; }
    auto nextPollAt() const noexcept { return flow_.nextPollAt(); }
    auto deadline() const noexcept { return flow_.deadline(); }

    void reset();
    void failPendingLogin();
    void cancel();
    bool startQr(QrLoginFlow::TimePoint now, QrLoginFlow::Duration lifetime,
                 QrLoginFlow::Duration interval);
    void advance(QrLoginFlow::TimePoint now);
    std::optional<QrLoginFlow::PollToken> beginPoll(QrLoginFlow::TimePoint now);
    std::expected<void, QrLoginError> completePoll(QrLoginFlow::PollToken token,
        const wtlogin::QrPollResult* observation, QrLoginFlow::TimePoint now);
    bool restoreAuthenticated();
    bool loginSucceeded();
    bool registrationSucceeded();

    void clearIdentity() { store_.clear(); }
    void setDeviceIdentity(DeviceIdentity device) { store_.setDeviceIdentity(std::move(device)); }
    void setAccountProfile(AccountProfile profile);
    bool restoreTickets(std::uint64_t uin, std::string uid, std::span<const std::uint8_t> a2,
                        std::span<const std::uint8_t> d2, std::span<const std::uint8_t, 16> d2Key);
    bool importTickets(const wtlogin::Login09ReplyView& response, std::uint64_t uin,
                       std::span<const std::uint8_t, 16> tgtgtKey);
    std::expected<void, std::string> saveKeystore(const std::string& path) const;

    void publish(QrLoginState previous);
    void syncSnapshot();
    QrLoginState publishedState() const noexcept { return state_.load(std::memory_order_relaxed); }
    std::uint64_t uin() const noexcept { return uin_.load(std::memory_order_relaxed); }
    std::string uid() const;
    std::optional<AccountProfile> accountProfile() const;

private:
    // The only mutable access to the state machine. Nothing outside this class
    // gets a QrLoginFlow reference, including the session orchestrator.
    template <typename Transition>
    decltype(auto) transition(Transition change) { return change(flow_); }

    BotSessionCallbacks& callbacks_;
    QrLoginFlow flow_;
    SessionStore store_;
    std::atomic<QrLoginState> state_{QrLoginState::Idle};
    std::atomic<std::uint64_t> uin_{0};
    mutable std::mutex identityMutex_;
    std::string uid_;
    std::optional<AccountProfile> profile_;
};

} // namespace deepsuki::qqnt::session::detail
