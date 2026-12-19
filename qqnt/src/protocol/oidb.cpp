module deepsuki.qqnt.protocol.oidb;
import std;
import deepsuki.qqnt.codec.mini_proto;

namespace deepsuki::qqnt::protocol {
std::vector<std::uint8_t> encodeOidb(std::uint32_t command, std::uint32_t service,
                                     std::span<const std::uint8_t> body,
                                     std::uint32_t reserved) {
    codec::ProtoWriter w;
    w.varintField(1, command);
    w.varintField(2, service);
    w.messageField(4, body);
    if (reserved != 0) {
        w.varintField(12, reserved);
    }
    return w.take();
}

std::expected<OidbEnvelope, std::string> decodeOidb(std::span<const std::uint8_t> payload) {
    codec::ProtoReader r(payload);
    OidbEnvelope env;
    std::uint32_t field = 0;
    std::uint32_t wt = 0;
    while (r.nextField(field, wt)) {
        switch (field) {
            case 1:
                if (wt != 0 || !r.readU32(env.command)) return std::unexpected("oidb: bad command");
                break;
            case 2:
                if (wt != 0 || !r.readU32(env.service)) return std::unexpected("oidb: bad service");
                break;
            case 3:
                if (wt != 0 || !r.readU32(env.result)) return std::unexpected("oidb: bad result");
                break;
            case 4:
                if (wt != 2 || !r.readBytesVec(env.body)) return std::unexpected("oidb: bad body");
                break;
            case 5:
                if (wt != 2 || !r.readString(env.message)) return std::unexpected("oidb: bad message");
                break;
            case 12:
                if (wt != 0 || !r.readU32(env.reserved)) return std::unexpected("oidb: bad reserved");
                break;
            default:
                if (!r.skipField(wt)) return std::unexpected("oidb: malformed field");
                break;
        }
    }
    if (!r.done()) return std::unexpected("oidb: truncated message");
    return env;
}

std::expected<OidbEnvelope, std::string> checkSimpleOidb(
    std::span<const std::uint8_t> oidbPayload,
    std::string_view cmdLabel) {
    auto oidb = decodeOidb(oidbPayload);
    if (!oidb.has_value()) {
        return std::unexpected(oidb.error());
    }
    if (oidb->result != 0) {
        return std::unexpected(
            std::string(cmdLabel) + " failed with result " + std::to_string(oidb->result) +
            (oidb->message.empty() ? "" : ": " + oidb->message));
    }
    return oidb;
}

std::expected<void, std::string> checkVoidOidb(
    std::span<const std::uint8_t> oidbPayload,
    std::string_view cmdLabel) {
    return checkSimpleOidb(oidbPayload, cmdLabel).transform([](OidbEnvelope&&) {});
}

}  // namespace deepsuki::qqnt::protocol
