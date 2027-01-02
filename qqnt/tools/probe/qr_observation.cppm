export module deepsuki.qqnt.cli.probe:qr_observation;

import :arguments;
import :msf_link;
import :signing;
import deepsuki.qqnt.platform.profile;

export namespace deepsuki::qqnt::cli::probe {

int observeQr(const Args& args, const platform::ClientProfile& profile,
              MsfLink& msf, SigningClient& signing);

} // namespace deepsuki::qqnt::cli::probe
