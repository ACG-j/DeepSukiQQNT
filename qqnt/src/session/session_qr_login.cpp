module;

module deepsuki.qqnt.session.session_qr_login;
import std;
import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.wtlogin.login_reply;
import deepsuki.qqnt.wtlogin.trans_emp;
import deepsuki.qqnt.session.bot_session_types;
import deepsuki.qqnt.session.qr_login_flow;
import deepsuki.qqnt.session.session_channel;
import deepsuki.qqnt.session.session_epoch;
import deepsuki.qqnt.session.session_registration;
import deepsuki.qqnt.session.session_secret;
import deepsuki.qqnt.session.session_state;
import deepsuki.qqnt.session.session_transport;

import mcpplibs.mwrap.openssl;
import mcpplibs.mwrap.trantor;

using namespace mcpplibs::mwrap::openssl::macros;

namespace deepsuki::qqnt::session::detail {

SessionQrLogin::SensitiveAttempt::~SensitiveAttempt() {
    cleanseBytes(req.packet);
    OPENSSL_cleanse(req.shareKey.data(), req.shareKey.size());
    OPENSSL_cleanse(req.clientPrivate.data(), req.clientPrivate.size());
    OPENSSL_cleanse(req.randomKey.data(), req.randomKey.size());
    cleanseBytes(qrSessionSig);
}

SessionQrLogin::SessionQrLogin(trantor::EventLoop* loop, const BotSessionConfig& config,
    BotSessionCallbacks& callbacks, const SessionEpoch& epoch, SessionState& state,
    SessionTransport& transport, LoginRequestSlot& request, SessionChannel& channel,
    SessionRegistration& registration)
    : loop(loop), config(config), callbacks(callbacks), epoch(epoch), state(state),
      transport(transport), request(request), channel(channel), registration(registration) {}

SessionQrLogin::~SessionQrLogin() = default;

void SessionQrLogin::clearEphemeral() noexcept { attempt.reset(); }

void SessionQrLogin::stopTimer(std::optional<trantor::TimerId>& timer) {
    if (timer) {
        loop->invalidateTimer(*timer);
        timer.reset();
    }
}

void SessionQrLogin::stopLoginTimers() {
    stopTimer(pollTimer);
    stopTimer(deadlineTimer);
}

void SessionQrLogin::failLogin(int retcode, std::string message, bool markFlowFailed) {
    channel.clearDeferred();
    stopLoginTimers();
    request.cancel();
    clearEphemeral();
    const auto prev = state.state();
    if (markFlowFailed) state.failPendingLogin();
    if (transport && !state.store().hasCredentials()) {
        transport->clearCredentials();
    }
    state.publish(prev);
    reportFailure(retcode, std::move(message));
}

void SessionQrLogin::reportFailure(int retcode, std::string message) {
    if (callbacks.onLoginResult) callbacks.onLoginResult(false, retcode, std::move(message));
}

// A completed terminal poll has already published its state. No other part
// of the session (transport identity, deferred channel requests) is reset here.
void SessionQrLogin::finishTerminalPoll(std::string message) {
    stopLoginTimers();
    clearEphemeral();
    reportFailure(-1, std::move(message));
}

void SessionQrLogin::requestQrCode(std::uint64_t gen) {
    if (gen != epoch.current()) return;
    auto req = wtlogin::buildTransEmp31(config.transport.profile, state.store().device().guid);
    if (!req) {
        failLogin(-1, req.error(), false);
        return;
    }
    attempt = std::make_unique<SensitiveAttempt>();
    attempt->req = std::move(*req);

    msf::SsoRequestOptions opts;
    opts.command = "wtlogin.trans_emp";
    opts.payload = attempt->req.packet;
    opts.protocol = codec::ServiceProtocol::Protocol12;
    opts.encrypt = codec::EncryptType::Empty;

    const std::weak_ptr<SessionQrLogin> weak = epoch.weak(this);
    request.send(
        std::move(opts),
        [weak, gen](std::expected<codec::SsoResponse, msf::SsoError> resp) {
            auto self = weak.lock();
            if (!self || gen != self->epoch.current()) return;
            self->request.forget();
            if (!resp) {
                self->failLogin(-1, resp.error().message, false);
                return;
            }
            if (resp->retcode != 0) {
                self->failLogin(resp->retcode,
                                "trans_emp 0x31 rejected: " + resp->extra, false);
                return;
            }
            auto qr = wtlogin::parseTransEmpReply(
                resp->payload, self->attempt->req.clientPrivate,
                self->config.transport.profile.wtloginServerPublicKey);
            if (!qr) {
                self->failLogin(-1, qr.error(), false);
                return;
            }
            if (qr->command != 0x31 || qr->retcode != 0 ||
                qr->qrUrl.empty() || qr->sig.empty()) {
                self->failLogin(qr->retcode, "trans_emp 0x31 invalid QR response", false);
                return;
            }
            std::vector<std::uint8_t> pngImage;
            const auto png = std::ranges::find(qr->tlvs, 0x17, &wtlogin::TlvEntry::tag);
            if (png != qr->tlvs.end()) {
                pngImage = png->value;
            }
            self->attempt->qrSessionSig = std::move(qr->sig);

            const auto prev = self->state.state();
            const auto now = QrLoginFlow::Clock::now();
            auto started = self->state.startQr(now, self->config.qrLifetime,
                                            self->config.qrPollInterval);
            if (!started) {
                self->failLogin(-1, "session: invalid QR flow configuration", false);
                return;
            }
            self->state.publish(prev);
            self->armDeadlineWatchdog(gen);
            if (self->callbacks.onQrCode) {
                self->callbacks.onQrCode(std::move(pngImage), std::move(qr->qrUrl));
            }
            self->scheduleNextPoll(gen);
        });
}

void SessionQrLogin::armDeadlineWatchdog(std::uint64_t gen) {
    stopTimer(deadlineTimer);
    const auto dl = state.deadline();
    if (!dl) return;
    const auto now = QrLoginFlow::Clock::now();
    const double delaySec = std::max(
        0.01,
        std::chrono::duration<double>(*dl - now).count() + 0.01);
    const std::weak_ptr<SessionQrLogin> weak = epoch.weak(this);
    deadlineTimer = loop->runAfter(delaySec, [weak, gen] {
        auto self = weak.lock();
        if (!self || gen != self->epoch.current()) return;
        self->deadlineTimer.reset();
        const auto prev = self->state.state();
        self->state.advance(QrLoginFlow::Clock::now());
        if (self->state.state() == QrLoginState::Expired) {
            self->stopLoginTimers();
            self->request.cancel();
            self->clearEphemeral();
            self->state.publish(prev);
            self->reportFailure(-1, "QR code expired");
        }
    });
}

void SessionQrLogin::scheduleNextPoll(std::uint64_t gen) {
    if (gen != epoch.current()) return;
    stopTimer(pollTimer);
    const auto nextAt = state.nextPollAt();
    if (!nextAt) return;
    const auto now = QrLoginFlow::Clock::now();
    const double delaySec = *nextAt <= now
                                ? 0.0
                                : std::chrono::duration<double>(*nextAt - now).count();
    const std::weak_ptr<SessionQrLogin> weak = epoch.weak(this);
    pollTimer = loop->runAfter(delaySec, [weak, gen] {
        auto self = weak.lock();
        if (!self || gen != self->epoch.current()) return;
        self->pollTimer.reset();
        self->executePoll(gen);
    });
}

void SessionQrLogin::executePoll(std::uint64_t gen) {
    if (gen != epoch.current() || !attempt) return;
    const auto now = QrLoginFlow::Clock::now();
    state.advance(now);
    if (state.state() == QrLoginState::Expired) {
        failLogin(-1, "QR code expired", false);
        return;
    }
    const auto token = state.beginPoll(now);
    if (!token) {
        if (state.nextPollAt()) {
            scheduleNextPoll(gen);
        }
        return;
    }
    auto pollPkt = wtlogin::buildTransEmp12(
        config.transport.profile, attempt->req, attempt->qrSessionSig);
    if (!pollPkt) {
        failLogin(-1, pollPkt.error(), true);
        return;
    }

    msf::SsoRequestOptions opts;
    opts.command = "wtlogin.trans_emp";
    opts.payload = std::move(*pollPkt);
    opts.protocol = codec::ServiceProtocol::Protocol12;
    opts.encrypt = codec::EncryptType::Empty;

    const std::weak_ptr<SessionQrLogin> weak = epoch.weak(this);
    const auto pollToken = *token;
    request.send(
        std::move(opts),
        [weak, gen, pollToken](
            std::expected<codec::SsoResponse, msf::SsoError> resp) {
            auto self = weak.lock();
            if (!self || gen != self->epoch.current() || !self->attempt) return;
            self->request.forget();
            const bool timedOut = !resp && resp.error().kind == msf::SsoError::Kind::Timeout;
            if (!resp && !timedOut) {
                if (resp.error().kind == msf::SsoError::Kind::Cancelled) return;
                self->failLogin(-1, resp.error().message, true);
                return;
            }
            wtlogin::QrPollResult pollResult;
            if (resp) {
                if (resp->retcode != 0) {
                    self->failLogin(resp->retcode,
                                    "trans_emp 0x12 rejected: " + resp->extra, true);
                    return;
                }
                auto code2d = wtlogin::decryptTransEmpCode2d(
                    resp->payload, self->attempt->req.clientPrivate,
                    self->config.transport.profile.wtloginServerPublicKey);
                if (!code2d) {
                    self->failLogin(-1, code2d.error(), true);
                    return;
                }
                auto parsed = wtlogin::parseTransEmp12Code2d(
                    *code2d, self->config.transport.profile.appId);
                cleanseBytes(*code2d);
                if (!parsed) {
                    self->failLogin(-1, parsed.error(), true);
                    return;
                }
                pollResult = std::move(*parsed);
            }

            const auto stateBeforeComplete = self->state.state();
            const auto completedAt = QrLoginFlow::Clock::now();
            auto completed = self->state.completePoll(
                pollToken, timedOut ? nullptr : &pollResult, completedAt);
            if (!completed) {
                if (completed.error() == QrLoginError::Expired) {
                    self->stopLoginTimers();
                    self->clearEphemeral();
                    self->state.publish(stateBeforeComplete);
                    self->reportFailure(-1, "QR code expired");
                } else if (completed.error() != QrLoginError::StalePoll) {
                    self->failLogin(-1, "QR poll status invalid", true);
                }
                return;
            }

            self->state.publish(stateBeforeComplete);
            switch (self->state.state()) {
                case QrLoginState::WaitingForScan:
                case QrLoginState::WaitingForConfirmation:
                    if (timedOut && self->callbacks.onDiagnostic) {
                        self->callbacks.onDiagnostic("warn", "二维码状态查询超时，将继续轮询同一张二维码");
                    }
                    self->scheduleNextPoll(gen);
                    break;
                case QrLoginState::Confirmed:
                    self->stopLoginTimers();
                    if (pollResult.confirmation) {
                        self->exchangeTickets(gen, pollResult);
                    } else {
                        self->failLogin(-1, "missing QR confirmation payload", true);
                    }
                    break;
                case QrLoginState::Expired:
                    self->finishTerminalPoll("QR code expired");
                    break;
                case QrLoginState::Cancelled:
                    self->finishTerminalPoll("QR code cancelled");
                    break;
                case QrLoginState::Failed:
                    self->finishTerminalPoll("QR code rejected");
                    break;
                default:
                    break;
            }
        });
}

void SessionQrLogin::exchangeTickets(std::uint64_t gen, const wtlogin::QrPollResult& result) {
    const auto& conf = *result.confirmation;
    if (gen != epoch.current() || !attempt || conf.tlv1e.size() != 16) {
        failLogin(-1, "invalid confirmation state", true);
        return;
    }
    std::array<std::uint8_t, 16> tgtgtKey{};
    std::copy_n(conf.tlv1e.data(), 16, tgtgtKey.begin());
    const std::uint64_t confirmedUin = conf.uin;

    auto login09 = wtlogin::buildQrLogin09FromConfirmation(
        config.transport.profile, attempt->req, state.store().device().guid, conf);
    if (!login09) {
        OPENSSL_cleanse(tgtgtKey.data(), tgtgtKey.size());
        failLogin(-1, login09.error(), true);
        return;
    }

    // The outer ServiceFrame carries the confirmed UIN even though EncryptEmpty is used.
    transport->setIdentity(confirmedUin, "");

    msf::SsoRequestOptions opts;
    opts.command = "wtlogin.login";
    opts.payload = std::move(*login09);
    opts.protocol = codec::ServiceProtocol::Protocol12;
    opts.encrypt = codec::EncryptType::Empty;

    const std::weak_ptr<SessionQrLogin> weak = epoch.weak(this);
    request.send(
        std::move(opts),
        [weak, gen, confirmedUin, tgtgtKey](
            std::expected<codec::SsoResponse, msf::SsoError> resp) mutable {
            ScopedKeyCleanse guard{tgtgtKey};

            auto self = weak.lock();
            if (!self || gen != self->epoch.current() || !self->attempt) return;
            self->request.forget();

            if (!resp) {
                if (resp.error().kind == msf::SsoError::Kind::Cancelled) return;
                self->failLogin(-1, resp.error().message, true);
                return;
            }
            if (resp->retcode != 0) {
                self->failLogin(resp->retcode,
                                "wtlogin.login SSO error: " + resp->extra, true);
                return;
            }

            auto plain = wtlogin::decryptLogin09Reply(resp->payload, self->attempt->req);
            if (!plain) {
                self->failLogin(-1, plain.error(), true);
                return;
            }
            ScopedBytesCleanse plainGuard{*plain};

            auto parsed = wtlogin::parseLogin09Payload(*plain);
            if (!parsed) {
                self->failLogin(-1, parsed.error(), true);
                return;
            }
            if (parsed->retcode != 0) {
                std::string errMsg = "wtlogin.login failed (code " +
                                     std::to_string(parsed->retcode) + ")";
                if (auto failure = wtlogin::parseLogin09Failure(*plain);
                    failure && failure->errorInfo) {
                    errMsg = failure->errorInfo->title + ": " +
                             failure->errorInfo->message;
                }
                self->failLogin(parsed->retcode, std::move(errMsg), true);
                return;
            }

            const auto prev = self->state.state();
            if (!self->state.importTickets(*parsed, confirmedUin, tgtgtKey)) {
                self->failLogin(-1, "incomplete or invalid ticket bundle", true);
                return;
            }
            if (!self->state.loginSucceeded()) {
                self->state.clearIdentity();
                self->failLogin(-1, "failed to commit credentials into flow", true);
                return;
            }

            self->clearEphemeral();
            self->transport.installCredentials(self->state.store());

            self->state.publish(prev);
            self->registration.registerSession(gen);
        });
}

} // namespace deepsuki::qqnt::session::detail
