// Offline-first protocol probe.
//
// Safety: uses only a placeholder uin, random ephemeral ECDH keys and the
// local qsign harness. No account credentials, no password login.

#include "probe/arguments.hpp"

#include <iostream>

int main(int argc, char** argv) {
    std::cout << std::unitbuf;
    return deepsuki::qqnt::cli::probe::runCli(argc, argv);
}
