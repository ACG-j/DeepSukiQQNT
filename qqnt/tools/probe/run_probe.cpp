#include "run_probe.hpp"
#include "arguments.hpp"
#include "offline_checks.hpp"
#include "msf_link.hpp"
#include "signing.hpp"
#include "heartbeat.hpp"
#include "qr_observation.hpp"

#include <iostream>
#include <trantor/net/EventLoop.h>
#include <trantor/net/EventLoopThread.h>

namespace deepsuki::qqnt::cli::probe {

namespace {

// Clients and their callbacks must be destroyed while the loop is still
// processing work. Declaring this before the clients also covers early returns.
struct LoopRuntime {
    trantor::EventLoopThread thread{"qqnt-probe"};
    trantor::EventLoop* loop;

    LoopRuntime() {
        thread.run();
        loop = thread.getLoop();
    }
    ~LoopRuntime() {
        loop->quit();
        thread.wait();
    }
};

} // namespace

int runProbe(const Args& args) {
    platform::ClientProfile profile;

    std::cout << "[probe] uin=" << args.uin << " seq=" << args.seq
              << " appId=" << profile.appId << " version=" << profile.version << "\n";

    if (args.dryRun) {
        return runDryRun(args);
    }

    LoopRuntime runtime;
    MsfLink msf(runtime.loop);
    SigningClient signing(runtime.loop);
    if (!msf.connect(args)) return 1;

    if (args.heartbeat) runHeartbeat(args, msf);
    if (args.qr) {
        const int result = observeQr(args, profile, msf, signing);
        if (result != 0) return result;
    }

    msf.stop();
    std::cout << "[probe] done\n";
    return 0;
}

} // namespace deepsuki::qqnt::cli::probe
