#pragma once

#include "deepsuki/qqnt/platform/profile.hpp"

namespace deepsuki::qqnt::cli::probe {

struct Args;
class MsfLink;
class SigningClient;
int observeQr(const Args& args, const platform::ClientProfile& profile,
              MsfLink& msf, SigningClient& signing);

} // namespace deepsuki::qqnt::cli::probe
