export module deepsuki.qqnt.session.qr_login_state;

export namespace deepsuki::qqnt::session {

enum class QrLoginState {
    Idle,
    WaitingForScan,
    WaitingForConfirmation,
    Confirmed,
    Authenticated,
    Online,
    Expired,
    Cancelled,
    Failed,
};

} // namespace deepsuki::qqnt::session
