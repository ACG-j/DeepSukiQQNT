module;
#include <array>
#include <cstdint>
#include <vector>

export module deepsuki.qqnt.wtlogin.qr_attempt;

export namespace deepsuki::qqnt::wtlogin {

struct TransEmp31Request {
    std::vector<std::uint8_t> packet;  // full wtlogin.trans_emp SSO body
    std::array<std::uint8_t, 16> shareKey{};
    std::array<std::uint8_t, 24> clientPrivate{};
    std::array<std::uint8_t, 16> randomKey{};
};

} // namespace deepsuki::qqnt::wtlogin
