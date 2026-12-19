#ifdef DEEPSUKI_QQNT_MODULES
module deepsuki.qqnt.util.qr_code;
import std;
#else
#include "deepsuki/qqnt/util/qr_code.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>
#endif

namespace deepsuki::qqnt::util::qr_detail {
namespace {

struct VersionSpec {
    int version;
    int numBlocks;
    int ecPerBlock;
    int dataCodewords;
};

// ISO/IEC 18004 Versions 1..15, Error Correction Level L.
constexpr std::array<VersionSpec, 15> kVersionSpecsL{{
    {1, 1, 7, 19},
    {2, 1, 10, 34},
    {3, 1, 15, 55},
    {4, 1, 20, 80},
    {5, 1, 26, 108},
    {6, 2, 18, 136},
    {7, 2, 20, 156},
    {8, 2, 24, 194},
    {9, 2, 30, 232},
    {10, 4, 18, 274},
    {11, 4, 20, 324},
    {12, 4, 24, 370},
    {13, 4, 26, 428},
    {14, 4, 30, 461},
    {15, 6, 22, 523},
}};

std::uint8_t gfMul(std::uint8_t a, std::uint8_t b) noexcept {
    std::uint8_t res = 0;
    for (int i = 0; i < 8; ++i) {
        if ((b & 1U) != 0) {
            res ^= a;
        }
        const bool hi = (a & 0x80U) != 0;
        a = static_cast<std::uint8_t>(a << 1);
        if (hi) {
            a ^= 0x1DU;  // GF(256) primitive polynomial x^8 + x^4 + x^3 + x^2 + 1 (0x11D)
        }
        b = static_cast<std::uint8_t>(b >> 1);
    }
    return res;
}

std::vector<std::uint8_t> computeRsDivisor(int degree) {
    std::vector<std::uint8_t> poly(static_cast<std::size_t>(degree), 0);
    poly.back() = 1;
    std::uint8_t root = 1;
    for (int i = 0; i < degree; ++i) {
        for (int j = 0; j < degree; ++j) {
            poly[static_cast<std::size_t>(j)] = gfMul(poly[static_cast<std::size_t>(j)], root);
            if (j + 1 < degree) {
                poly[static_cast<std::size_t>(j)] ^= poly[static_cast<std::size_t>(j + 1)];
            }
        }
        root = gfMul(root, 0x02U);
    }
    return poly;
}

std::vector<std::uint8_t> computeRsRemainder(
    std::span<const std::uint8_t> data,
    std::span<const std::uint8_t> divisor) {
    std::vector<std::uint8_t> rem(divisor.size(), 0);
    for (const std::uint8_t b : data) {
        const std::uint8_t factor = static_cast<std::uint8_t>(b ^ rem[0]);
        std::copy(rem.begin() + 1, rem.end(), rem.begin());
        rem.back() = 0;
        for (std::size_t i = 0; i < divisor.size(); ++i) {
            rem[i] ^= gfMul(divisor[i], factor);
        }
    }
    return rem;
}

void appendBits(std::vector<std::uint8_t>& bytes, int& bitCount, std::uint32_t value, int nBits) {
    for (int i = nBits - 1; i >= 0; --i) {
        if ((bitCount % 8) == 0) {
            bytes.push_back(0);
        }
        if (((value >> i) & 1U) != 0) {
            bytes.back() |= static_cast<std::uint8_t>(1U << (7 - (bitCount % 8)));
        }
        ++bitCount;
    }
}

}  // namespace

std::expected<EncodedCodewords, std::string> encodeCodewords(std::string_view text) {
    if (text.empty()) {
        return std::unexpected("qr: input text must not be empty");
    }

    const VersionSpec* chosen = nullptr;
    for (const auto& spec : kVersionSpecsL) {
        const int ccBits = spec.version <= 9 ? 8 : 16;
        const int headerBits = 4 + ccBits;
        const std::size_t capBytes = static_cast<std::size_t>(spec.dataCodewords);
        const std::size_t neededBits = static_cast<std::size_t>(headerBits) + text.size() * 8;
        if (neededBits <= capBytes * 8) {
            chosen = &spec;
            break;
        }
    }
    if (!chosen) {
        return std::unexpected("qr: input exceeds version 15 capacity");
    }

    std::vector<std::uint8_t> dataBuf;
    dataBuf.reserve(static_cast<std::size_t>(chosen->dataCodewords));
    int bitLen = 0;

    appendBits(dataBuf, bitLen, 0x04U, 4);  // Byte mode
    appendBits(dataBuf, bitLen, static_cast<std::uint32_t>(text.size()),
               chosen->version <= 9 ? 8 : 16);
    for (const unsigned char ch : text) {
        appendBits(dataBuf, bitLen, ch, 8);
    }

    const int capacityBits = chosen->dataCodewords * 8;
    const int terminatorBits = std::min(4, capacityBits - bitLen);
    if (terminatorBits > 0) {
        appendBits(dataBuf, bitLen, 0, terminatorBits);
    }
    const int remBits = (8 - (bitLen % 8)) % 8;
    if (remBits > 0) {
        appendBits(dataBuf, bitLen, 0, remBits);
    }

    for (std::uint8_t pad = 0xECU; static_cast<int>(dataBuf.size()) < chosen->dataCodewords;
         pad = (pad == 0xECU ? 0x11U : 0xECU)) {
        dataBuf.push_back(pad);
    }

    const int numBlocks = chosen->numBlocks;
    const int ecLen = chosen->ecPerBlock;
    const int shortLen = chosen->dataCodewords / numBlocks;
    const int numShortBlocks = numBlocks - (chosen->dataCodewords % numBlocks);
    const auto divisor = computeRsDivisor(ecLen);

    std::vector<std::vector<std::uint8_t>> dataBlocks(static_cast<std::size_t>(numBlocks));
    std::vector<std::vector<std::uint8_t>> ecBlocks(static_cast<std::size_t>(numBlocks));
    std::size_t offset = 0;
    for (int i = 0; i < numBlocks; ++i) {
        const int blockLen = shortLen + (i < numShortBlocks ? 0 : 1);
        dataBlocks[static_cast<std::size_t>(i)].assign(
            dataBuf.begin() + static_cast<std::ptrdiff_t>(offset),
            dataBuf.begin() + static_cast<std::ptrdiff_t>(offset + blockLen));
        ecBlocks[static_cast<std::size_t>(i)] =
            computeRsRemainder(dataBlocks[static_cast<std::size_t>(i)], divisor);
        offset += static_cast<std::size_t>(blockLen);
    }

    std::vector<std::uint8_t> finalCodewords;
    finalCodewords.reserve(static_cast<std::size_t>(chosen->dataCodewords + numBlocks * ecLen));
    const int maxBlockDataLen = shortLen + (numShortBlocks == numBlocks ? 0 : 1);
    for (int col = 0; col < maxBlockDataLen; ++col) {
        for (int b = 0; b < numBlocks; ++b) {
            const auto& blk = dataBlocks[static_cast<std::size_t>(b)];
            if (static_cast<std::size_t>(col) < blk.size()) {
                finalCodewords.push_back(blk[static_cast<std::size_t>(col)]);
            }
        }
    }
    for (int col = 0; col < ecLen; ++col) {
        for (int b = 0; b < numBlocks; ++b) {
            finalCodewords.push_back(ecBlocks[static_cast<std::size_t>(b)][static_cast<std::size_t>(col)]);
        }
    }

    return EncodedCodewords{chosen->version, std::move(finalCodewords)};
}

} // namespace deepsuki::qqnt::util::qr_detail
