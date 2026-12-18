#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <span>
#include <vector>

#include "deepsuki/qqnt/crypto/secp192k1.hpp"

namespace session_lifecycle_test {

class MockLogin {
public:
    MockLogin();

    const deepsuki::qqnt::crypto::Secp192K1::KeyPair& serverKeys() const noexcept { return serverKeys_; }
    const std::array<std::uint8_t, 16>& issuedD2Key() const noexcept { return issuedD2Key_; }
    int pollCount() const noexcept { return pollCount_.load(std::memory_order_relaxed); }
    void dropFirstConfirmationPoll() { dropConfirmationPoll_.store(true, std::memory_order_relaxed); }

    // An empty packet means the synthetic server does not answer this poll.
    std::vector<std::uint8_t> transEmpReply(std::span<const std::uint8_t> wtPacket, std::uint64_t uin);
    std::vector<std::uint8_t> login09Reply(std::span<const std::uint8_t> wtPacket) const;

private:
    deepsuki::qqnt::crypto::Secp192K1::KeyPair serverKeys_;
    std::atomic<bool> dropConfirmationPoll_{false};
    std::atomic<int> pollCount_{0};

    const std::array<std::uint8_t, 16> tgtgtKey_{1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
    const std::array<std::uint8_t, 8> noPicSig_{1,1,2,2,3,3,4,4};
    const std::array<std::uint8_t, 8> tempA1_{5,5,6,6,7,7,8,8};
    const std::array<std::uint8_t, 16> issuedD2Key_{9,9,8,8,7,7,6,6,5,5,4,4,3,3,2,2};
};

} // namespace session_lifecycle_test
