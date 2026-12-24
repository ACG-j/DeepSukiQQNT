module;

module deepsuki.qqnt.session.session_store;
import std;
import deepsuki.qqnt.session.credential_store;
import deepsuki.qqnt.session.session_identity;
import deepsuki.qqnt.session.session_secret;

import mcpplibs.mwrap.openssl;

using namespace mcpplibs::mwrap::openssl::macros;

namespace deepsuki::qqnt::session {

namespace {

void cleanseString(std::string& s) noexcept {
    if (!s.empty()) {
        OPENSSL_cleanse(s.data(), s.size());
        s.clear();
    }
}

void assignClean(std::vector<std::uint8_t>& dst, std::span<const std::uint8_t> src) {
    detail::cleanseBytes(dst);
    dst.assign(src.begin(), src.end());
}

} // namespace

SessionStore::~SessionStore() { clear(); }

void SessionStore::clear() noexcept {
    credentials_.clear();
    uin_ = 0;
    uid_.clear();
    accountProfile_.reset();
    detail::cleanseBytes(a1_);
    detail::cleanseBytes(a1Key_);
    detail::cleanseBytes(a2Key_);
    detail::cleanseBytes(noPicSig_);
    detail::cleanseBytes(tgtgtKey_);
    detail::cleanseBytes(st_);
    detail::cleanseBytes(stKey_);
    detail::cleanseBytes(stWeb_);
    detail::cleanseBytes(skey_);
    detail::cleanseBytes(superKey_);
    detail::cleanseBytes(ksid_);
    detail::cleanseBytes(wtSessionTicket_);
    detail::cleanseBytes(wtSessionTicketKey_);
    clearPsKeys();
}

void SessionStore::clearPsKeys() noexcept {
    for (auto& [k, v] : pskeys_) {
        cleanseString(v);
    }
    pskeys_.clear();
}

void SessionStore::setIdentity(std::uint64_t uin, std::string uid) {
    uin_ = uin;
    uid_ = std::move(uid);
}

void SessionStore::setAccountProfile(AccountProfile profile) {
    accountProfile_ = std::move(profile);
}

void SessionStore::setDeviceIdentity(DeviceIdentity device) {
    device_ = std::move(device);
}

std::expected<void, CredentialError> SessionStore::replaceCoreTickets(
    std::span<const std::uint8_t> a2,
    std::span<const std::uint8_t> d2,
    std::span<const std::uint8_t> d2Key) {
    return credentials_.replace(a2, d2, d2Key);
}

void SessionStore::setExtraTicket(std::uint16_t tag, std::span<const std::uint8_t> value) {
    switch (tag) {
        case 0x103: assignClean(stWeb_, value); break;
        case 0x106: assignClean(a1_, value); break;
        case 0x108: assignClean(ksid_, value); break;
        case 0x10c: assignClean(a1Key_, value); break;
        case 0x10d: assignClean(a2Key_, value); break;
        case 0x10e: assignClean(stKey_, value); break;
        case 0x114: assignClean(st_, value); break;
        case 0x120: assignClean(skey_, value); break;
        case 0x133: assignClean(wtSessionTicket_, value); break;
        case 0x134: assignClean(wtSessionTicketKey_, value); break;
        case 0x16a: assignClean(noPicSig_, value); break;
        case 0x16d: assignClean(superKey_, value); break;
        default: break;
    }
}

void SessionStore::setTgtgtKey(std::span<const std::uint8_t> value) {
    assignClean(tgtgtKey_, value);
}

void SessionStore::setPsKey(std::string domain, std::string key) {
    if (auto it = pskeys_.find(domain); it != pskeys_.end()) {
        cleanseString(it->second);
    }
    pskeys_[std::move(domain)] = std::move(key);
}

} // namespace deepsuki::qqnt::session
