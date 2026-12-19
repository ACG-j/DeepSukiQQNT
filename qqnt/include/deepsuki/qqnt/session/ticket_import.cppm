module;
#include <cstdint>
#include <expected>
#include <span>

export module deepsuki.qqnt.session.ticket_import;
import deepsuki.qqnt.session.credential_store;
import deepsuki.qqnt.wtlogin.login_reply;

export namespace deepsuki::qqnt::session {

enum class TicketImportError {
    LoginFailed,
    MissingTicket,
    DuplicateTicket,
    InvalidTicket,
    MalformedBundle,
    AmbiguousTicket,
};

// Imports only a complete successful A2/D2/D2Key set; a failure leaves the
// previously stored credentials unchanged. Other login TLVs remain separate.
std::expected<void, TicketImportError>
importLogin09Tickets(const wtlogin::Login09ReplyView& response, CredentialStore& store);

// Also handles the observed 0x119 TEA-encrypted ticket bundle, using the
// temporary TGTGT key from QR confirmation. Decrypted material is cleansed
// after the validated tickets have been copied into the store.
std::expected<void, TicketImportError>
importLogin09Tickets(const wtlogin::Login09ReplyView& response, CredentialStore& store,
                     std::span<const std::uint8_t, 16> tgtgtKey);

} // namespace deepsuki::qqnt::session
