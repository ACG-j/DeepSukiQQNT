module deepsuki.qqnt.session.session_state;
import std;
import deepsuki.qqnt.session.keystore_file;
import deepsuki.qqnt.session.qr_login_flow;
import deepsuki.qqnt.session.session_import;
import deepsuki.qqnt.session.session_store;
import deepsuki.qqnt.wtlogin.login_reply;
import deepsuki.qqnt.wtlogin.trans_emp;

namespace deepsuki::qqnt::session::detail {

void SessionState::reset() { transition([](auto& flow) { flow.reset(); }); }

void SessionState::failPendingLogin() {
    transition([](auto& flow) {
        if (flow.state() == QrLoginState::Confirmed) {
            (void)flow.loginFailed();
        } else if (flow.state() == QrLoginState::WaitingForScan ||
                   flow.state() == QrLoginState::WaitingForConfirmation) {
            (void)flow.cancel();
        }
    });
}

void SessionState::cancel() { transition([](auto& flow) { (void)flow.cancel(); }); }

bool SessionState::startQr(QrLoginFlow::TimePoint now, QrLoginFlow::Duration lifetime,
                           QrLoginFlow::Duration interval) {
    return transition([&](auto& flow) { return flow.start(now, lifetime, interval).has_value(); });
}

void SessionState::advance(QrLoginFlow::TimePoint now) {
    transition([&](auto& flow) { flow.advance(now); });
}

std::optional<QrLoginFlow::PollToken> SessionState::beginPoll(QrLoginFlow::TimePoint now) {
    return transition([&](auto& flow) { return flow.beginPoll(now); });
}

std::expected<void, QrLoginError> SessionState::completePoll(QrLoginFlow::PollToken token,
    const wtlogin::QrPollResult* observation, QrLoginFlow::TimePoint now) {
    return transition([&](auto& flow) {
        return observation ? flow.completePoll(token, *observation, now)
                           : flow.completePoll(token, QrPollStatus::NoResponse, now);
    });
}

bool SessionState::restoreAuthenticated() {
    const auto& creds = store_.credentials();
    return transition([&](auto& flow) {
        return flow.restoreAuthenticated(creds.a2(), creds.d2(), creds.d2Key()).has_value();
    });
}

bool SessionState::loginSucceeded() {
    const auto& creds = store_.credentials();
    return transition([&](auto& flow) {
        return flow.loginSucceeded(creds.a2(), creds.d2(), creds.d2Key()).has_value();
    });
}

bool SessionState::registrationSucceeded() {
    return transition([](auto& flow) { return flow.registrationSucceeded().has_value(); });
}

bool SessionState::restoreTickets(std::uint64_t uin, std::string uid,
    std::span<const std::uint8_t> a2, std::span<const std::uint8_t> d2,
    std::span<const std::uint8_t, 16> d2Key) {
    if (!store_.replaceCoreTickets(a2, d2, d2Key)) return false;
    store_.setIdentity(uin, std::move(uid));
    return true;
}

bool SessionState::importTickets(const wtlogin::Login09ReplyView& response, std::uint64_t uin,
                                 std::span<const std::uint8_t, 16> tgtgtKey) {
    return importLogin09Session(response, uin, store_, tgtgtKey).has_value();
}

void SessionState::setAccountProfile(AccountProfile profile) {
    store_.setAccountProfile(std::move(profile));
    std::lock_guard lock(identityMutex_);
    profile_ = store_.accountProfile();
}

std::expected<void, std::string> SessionState::saveKeystore(const std::string& path) const {
    if (!store_.hasCredentials() || store_.uin() == 0 || store_.uid().empty()) {
        return std::unexpected(std::string("no credentials to save"));
    }
    KeystoreSnapshot snap;
    snap.uin = store_.uin();
    snap.uid = store_.uid();
    snap.deviceName = store_.device().deviceName;
    snap.guid = store_.device().guid;
    const auto& creds = store_.credentials();
    snap.a2.assign(creds.a2().begin(), creds.a2().end());
    snap.d2.assign(creds.d2().begin(), creds.d2().end());
    if (creds.d2Key().size() == 16) {
        std::copy(creds.d2Key().begin(), creds.d2Key().end(), snap.d2Key.begin());
    }
    return saveKeystoreFile(path, snap);
}

void SessionState::syncSnapshot() {
    state_.store(flow_.state(), std::memory_order_relaxed);
    uin_.store(store_.uin(), std::memory_order_relaxed);
    std::lock_guard lock(identityMutex_);
    uid_ = store_.uid();
    profile_ = store_.accountProfile();
}

void SessionState::publish(QrLoginState previous) {
    const auto current = flow_.state();
    syncSnapshot();
    if (current != previous && callbacks_.onStateChanged) callbacks_.onStateChanged(current);
}

std::string SessionState::uid() const {
    std::lock_guard lock(identityMutex_);
    return uid_;
}

std::optional<AccountProfile> SessionState::accountProfile() const {
    std::lock_guard lock(identityMutex_);
    return profile_;
}

} // namespace deepsuki::qqnt::session::detail
