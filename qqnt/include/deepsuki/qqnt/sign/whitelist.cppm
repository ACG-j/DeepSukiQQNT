export module deepsuki.qqnt.sign.whitelist;
import std;

export namespace deepsuki::qqnt::sign {

// Commands requiring an external SecInfo signature in SsoReserveFields field 24.
[[nodiscard]] bool isWhitelistedCommand(std::string_view cmd) noexcept;

} // namespace deepsuki::qqnt::sign
