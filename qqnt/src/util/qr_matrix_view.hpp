#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace deepsuki::qqnt::util::qr_detail {

// Borrow a completed row-major matrix for synchronous, read-only access.
struct MatrixView {
    int size;
    std::span<const std::uint8_t> modules;

    [[nodiscard]] bool module(int x, int y) const noexcept {
        if (x < 0 || x >= size || y < 0 || y >= size) {
            return false;
        }
        return modules[static_cast<std::size_t>(y * size + x)] != 0;
    }
};

} // namespace deepsuki::qqnt::util::qr_detail
