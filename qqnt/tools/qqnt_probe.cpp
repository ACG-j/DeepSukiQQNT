// Offline packet verification and read-only QR probe against live MSF and a
// local qsign harness. No account credentials, no password login.

import std;
import deepsuki.qqnt.cli.probe;

int main(int argc, char** argv) {
    std::cout << std::unitbuf;
    return deepsuki::qqnt::cli::probe::runCli(argc, argv);
}
