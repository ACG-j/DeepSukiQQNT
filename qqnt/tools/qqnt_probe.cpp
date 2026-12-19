// Offline-first protocol probe.
//
// Safety: uses only a placeholder uin, random ephemeral ECDH keys and the
// local qsign harness. No account credentials, no password login.

#include "probe/arguments.hpp"
#include "probe/run_probe.hpp"

#include <iostream>

int main(int argc, char** argv) {
    using namespace deepsuki::qqnt::cli::probe;
    std::cout << std::unitbuf;
    Args args;
    if (!parseArgs(argc, argv, args)) {
        printUsage();
        return 2;
    }
    if (!initializeSequence(args)) return 2;
    return runProbe(args);
}
