module;
#include <trantor/net/EventLoop.h>

module deepsuki.qqnt.session.session_channel;
import std;
import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.sign.qsign_types;
import deepsuki.qqnt.session.qr_login_state;

namespace deepsuki::qqnt::session::detail {
namespace {
bool isSecurityKeyEstablishment(std::string_view command) {
    return command == "trpc.o3.ecdh_access.EcdhAccess.SsoSecureA2Establish" ||
           command == "trpc.o3.ecdh_access.EcdhAccess.SsoEstablishShareKey" ||
           command == "trpc.o3.ecdh_access.EcdhAccess.SsoSecureAccess" ||
           command == "trpc.o3.ecdh_access.EcdhAccess.SsoSecureA2Access";
}

} // namespace

void SessionChannel::stopChannelPoll() {
    if (hasChannelPollTimer) {
        loop->invalidateTimer(channelPollTimer);
        hasChannelPollTimer = false;
    }
    channelPollPending = false;
    channelPollFailed = false;
}

void SessionChannel::diagnostic(std::string level, std::string message) {
    if (callbacks.onDiagnostic) callbacks.onDiagnostic(std::move(level), std::move(message));
}

void SessionChannel::relayChannelRequests(std::uint64_t gen, std::vector<sign::SecurityChannelRequest> requests) {
    if (gen != epoch.current() || !transport || !channelSupported ||
        config.transport.signUrl.empty()) {
        return;
    }
    const auto loginState = state.state();
    const bool authenticated =
        (loginState == QrLoginState::Authenticated || loginState == QrLoginState::Online) &&
        state.store().hasCredentials();
    // The worker can return its key exchange and the associated report together
    // while signing wtlogin.login. Both belong to the authenticated session.
    const bool waitForTickets = !authenticated && std::ranges::any_of(requests, [](const auto& req) {
        return req.id != 0 && isSecurityKeyEstablishment(req.command);
    });
    for (auto& req : requests) {
        if (req.id == 0 || req.command.empty()) {
            continue;
        }
        if (waitForTickets) {
            const auto duplicate = std::find_if(deferredAuthenticatedChannelRequests.begin(),
                deferredAuthenticatedChannelRequests.end(), [&req](const auto& entry) { return entry.id == req.id; });
            if (duplicate == deferredAuthenticatedChannelRequests.end()) {
                if (deferredAuthenticatedChannelRequests.size() >= 32) {
                    diagnostic("warn", "待认证安全通道请求过多");
                } else {
                    deferredAuthenticatedChannelRequests.push_back(std::move(req));
                    diagnostic("info", "安全通道请求等待登录票据");
                }
            }
            continue;
        }
        if (activeChannelRequestIds.size() >= 256) {
            activeChannelRequestIds.clear();
        }
        if (!activeChannelRequestIds.insert(req.id).second) {
            continue;
        }

        msf::SsoRequestOptions opts;
        opts.command = req.command;
        opts.payload = std::move(req.payload);
        if (authenticated) {
            opts.protocol = codec::ServiceProtocol::Protocol12;
            opts.encrypt = codec::EncryptType::D2Key;
        } else {
            opts.protocol = codec::ServiceProtocol::Protocol13;
            opts.encrypt = codec::EncryptType::Empty;
        }
        opts.signIfWhitelisted = true;

        const std::weak_ptr<SessionChannel> weak = epoch.weak(this);
        const std::uint64_t reqId = req.id;
        std::string cmd = req.command;
        transport->sendRequest(
            std::move(opts),
            [weak, gen, reqId, cmd = std::move(cmd)](
                std::expected<codec::SsoResponse, msf::SsoError> resp) mutable {
                auto self = weak.lock();
                if (!self || gen != self->epoch.current() || !self->transport) {
                    return;
                }
                if (!self->channelSupported) {
                    self->activeChannelRequestIds.erase(reqId);
                    self->notifyRequestsDrained(gen);
                    return;
                }
                const bool ok = resp.has_value() && resp->retcode == 0;
                const bool securityEstablish = isSecurityKeyEstablishment(cmd);
                const bool securityReport = cmd == "trpc.o3.report.Report.SsoReport";
                if (securityEstablish || securityReport) {
                    const std::string name = securityEstablish ? "安全通道密钥建立" : "安全通道上报";
                    self->diagnostic(ok ? "info" : "warn", name + (ok ? "请求已响应" : "请求失败"));
                }
                std::string label = cmd;
                if (!ok) {
                    label = resp ? ("sso_ret_" + std::to_string(resp->retcode))
                                 : resp.error().message;
                }
                const std::span<const std::uint8_t> payload =
                    ok ? std::span<const std::uint8_t>(resp->payload)
                       : std::span<const std::uint8_t>{};
                self->transport->completeSecurityChannelRequest(
                    reqId, ok, std::move(label), payload,
                    [weak, gen, reqId](std::expected<sign::SecurityChannelBatch, std::string> next) {
                        auto inner = weak.lock();
                        if (!inner || gen != inner->epoch.current()) {
                            return;
                        }
                        inner->activeChannelRequestIds.erase(reqId);
                        if (!next) {
                            inner->diagnostic("warn", "安全通道响应回传失败");
                        } else if (!next->supported) {
                            inner->diagnostic("warn", "签名服务不支持安全通道响应回传");
                            inner->channelSupported = false;
                            inner->stopChannelPoll();
                        } else if (!next->requests.empty()) {
                            inner->relayChannelRequests(gen, std::move(next->requests));
                        }
                        inner->notifyRequestsDrained(gen);
                    });
            });
    }
}

void SessionChannel::syncSecurityChannelThen(std::uint64_t gen, std::string uinOverride, Completion onDone) {
    if (!transport || !channelSupported || config.transport.signUrl.empty()) {
        onDone();
        return;
    }
    const std::weak_ptr<SessionChannel> weak = epoch.weak(this);
    transport->updateSecurityChannelSession(
        std::move(uinOverride), std::chrono::milliseconds{100},
        [weak, gen, onDone = std::move(onDone)](
            std::expected<sign::SecurityChannelBatch, std::string> batch) mutable {
            auto self = weak.lock();
            if (!self || gen != self->epoch.current()) {
                return;
            }
            if (!batch) {
                self->diagnostic("warn", "安全通道初始化失败，登录流程继续");
            } else if (!batch->supported) {
                self->diagnostic("warn", "签名服务未提供安全通道接口");
                self->channelSupported = false;
                self->stopChannelPoll();
            } else {
                self->diagnostic("info", "安全通道初始化完成，待处理请求数：" + std::to_string(batch->requests.size()));
                if (!batch->requests.empty()) self->relayChannelRequests(gen, std::move(batch->requests));
            }
            onDone();
        });
}

void SessionChannel::startChannelPoll(std::uint64_t gen) {
    stopChannelPoll();
    if (!transport || !channelSupported || config.transport.signUrl.empty()) {
        return;
    }
    const std::weak_ptr<SessionChannel> weak = epoch.weak(this);
    hasChannelPollTimer = true;
    channelPollTimer = loop->runEvery(15.0, [weak, gen] {
        auto self = weak.lock();
        if (!self || gen != self->epoch.current() ||
            self->state.state() != QrLoginState::Online ||
            !self->transport || !self->channelSupported ||
            self->channelPollPending) {
            return;
        }
        self->channelPollPending = true;
        self->transport->pollSecurityChannelRequests(
            std::chrono::milliseconds{0},
            [weak, gen](std::expected<sign::SecurityChannelBatch, std::string> batch) {
                auto inner = weak.lock();
                if (!inner || gen != inner->epoch.current()) {
                    return;
                }
                inner->channelPollPending = false;
                if (!batch) {
                    if (!inner->channelPollFailed) inner->diagnostic("warn", "安全通道轮询失败，正在重试");
                    inner->channelPollFailed = true;
                    return;
                }
                if (inner->channelPollFailed) inner->diagnostic("info", "安全通道轮询已恢复");
                inner->channelPollFailed = false;
                if (!batch->supported) {
                    inner->diagnostic("warn", "签名服务未提供安全通道轮询");
                    inner->channelSupported = false;
                    inner->stopChannelPoll();
                    return;
                }
                if (batch && !batch->requests.empty()) {
                    inner->relayChannelRequests(gen, std::move(batch->requests));
                }
            });
    });
}

void SessionChannel::notifyRequestsDrained(std::uint64_t gen) {
    if (gen != epoch.current()) return;
    if (!requestsDrained || !activeChannelRequestIds.empty()) return;
    auto resume = std::move(requestsDrained);
    requestsDrained = {};
    resume(gen);
}

void SessionChannel::relayAuthenticatedRequests(std::uint64_t gen) {
    requestsDrained = {};
    if (!deferredAuthenticatedChannelRequests.empty()) {
        auto pending = std::move(deferredAuthenticatedChannelRequests);
        deferredAuthenticatedChannelRequests.clear();
        relayChannelRequests(gen, std::move(pending));
    }
}

bool SessionChannel::waitForRequests(RequestsDrained resume) {
    if (channelSupported && !activeChannelRequestIds.empty()) {
        if (!requestsDrained) {
            requestsDrained = std::move(resume);
            diagnostic("info", "等待安全通道建立完成后再注册上线");
        }
        return true;
    }
    requestsDrained = {};
    return false;
}

} // namespace deepsuki::qqnt::session::detail
