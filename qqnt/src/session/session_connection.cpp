module;
#include <trantor/net/EventLoop.h>

module deepsuki.qqnt.session.session_connection;
import std;
import deepsuki.qqnt.msf.sso_types;

namespace deepsuki::qqnt::session::detail {

void SessionConnection::connectQr(std::uint64_t gen, msf::SsoConnectCallback onConnected) {
    loginStartPending = gen;
    connect(gen, [this, onConnected = std::move(onConnected)](std::string error) {
        loginStartPending = 0;
        onConnected(std::move(error));
    });
}

void SessionConnection::connect(std::uint64_t gen, msf::SsoConnectCallback onConnected) {
    auto weak = epoch.weak(this);
    transport->connect([weak, gen, onConnected = std::move(onConnected)](std::string error) {
        auto self = weak.lock();
        if (!self || gen != self->epoch.current()) return;
        onConnected(std::move(error));
    });
}

void SessionConnection::setReconnecting(bool value) {
    reconnecting.store(value, std::memory_order_relaxed);
}

void SessionConnection::cancelReconnectTimer() {
    if (hasReconnectTimer) {
        loop->invalidateTimer(reconnectTimer);
        hasReconnectTimer = false;
    }
}

void SessionConnection::stopReconnect() {
    cancelReconnectTimer();
    setReconnecting(false);
    reconnectAttempts = 0;
}

void SessionConnection::scheduleReconnect(std::uint64_t gen, const std::string& reason,
                                          std::function<void()> onConnected) {
    if (!isReconnecting() || hasReconnectTimer || gen != epoch.current() || !transport ||
        !state.store().hasCredentials()) return;
    const auto initial = std::max(config.reconnectInitialDelay, std::chrono::milliseconds{1});
    const auto maximum = std::max(config.reconnectMaxDelay, initial);
    auto delay = initial;
    for (unsigned i = 0; i < reconnectAttempts && delay < maximum; ++i) {
        delay = delay > maximum / 2 ? maximum : delay * 2;
    }
    if (reconnectAttempts < 32) ++reconnectAttempts;
    if (callbacks.onReconnect) callbacks.onReconnect(reconnectAttempts, delay, reason);
    auto weak = epoch.weak(this);
    hasReconnectTimer = true;
    reconnectTimer = loop->runAfter(static_cast<double>(delay.count()) / 1000.0,
        [weak, gen, onConnected = std::move(onConnected)] {
            auto self = weak.lock();
            if (!self || gen != self->epoch.current() || !self->isReconnecting()) return;
            self->hasReconnectTimer = false;
            self->connect(gen, [weak, onConnected](std::string error) {
                auto current = weak.lock();
                if (!current || !current->isReconnecting()) return;
                // The transport disconnect callback schedules the next attempt on failure.
                if (error.empty()) onConnected();
            });
        });
}

} // namespace deepsuki::qqnt::session::detail
