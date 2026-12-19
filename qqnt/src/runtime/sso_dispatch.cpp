module deepsuki.qqnt.runtime.sso_dispatch;
import std;
import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.msf.sso_types;

namespace deepsuki::qqnt::runtime::detail {

msf::SsoRequestOptions makeDefaultSsoOptions(std::string command, std::vector<std::uint8_t> payload) {
    msf::SsoRequestOptions opts;
    opts.command = std::move(command);
    opts.payload = std::move(payload);
    opts.protocol = codec::ServiceProtocol::Protocol12;
    opts.encrypt = codec::EncryptType::D2Key;
    opts.signIfWhitelisted = true;
    return opts;
}

} // namespace deepsuki::qqnt::runtime::detail
