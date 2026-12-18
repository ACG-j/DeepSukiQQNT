#include "session_lifecycle_fixture.hpp"

#include <trantor/net/EventLoop.h>

#include <future>

namespace session_lifecycle_test {

LoopbackMockServer::~LoopbackMockServer() { stop(); }

void LoopbackMockServer::start() {
    std::promise<void> started;
    auto ready = started.get_future();
    loop_->runInLoop([this, &started] {
        msf_.start(mockUin_);
        sign_.start(mockUin_);
        started.set_value();
    });
    ready.wait();
}

void LoopbackMockServer::stop() {
    if (stopped_.exchange(true)) return;
    std::promise<void> stopped;
    auto done = stopped.get_future();
    loop_->runInLoop([this, &stopped] {
        msf_.stop();
        sign_.stop();
        stopped.set_value();
    });
    done.wait();
}

} // namespace session_lifecycle_test
