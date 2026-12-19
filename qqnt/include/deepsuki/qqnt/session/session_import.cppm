module;
#include <cstdint>
#include <expected>
#include <span>

export module deepsuki.qqnt.session.session_import;
import deepsuki.qqnt.session.session_store;
import deepsuki.qqnt.session.ticket_import;
import deepsuki.qqnt.wtlogin.login_reply;

export namespace deepsuki::qqnt::session {

// Imports complete A2/D2/D2Key tickets plus supplementary session metadata
// (UID from 0x543, profile from 0x11A, PSKeys from 0x512, A1/St/SKey/etc.)
// atomically with respect to core ticket validation.
std::expected<void, TicketImportError>
importLogin09Session(const wtlogin::Login09ReplyView& response,
                     std::uint64_t uin,
                     SessionStore& store,
                     std::span<const std::uint8_t, 16> tgtgtKey);

} // namespace deepsuki::qqnt::session
