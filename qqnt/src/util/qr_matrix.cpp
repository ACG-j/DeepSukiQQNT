#ifdef DEEPSUKI_QQNT_MODULES
module deepsuki.qqnt.util.qr_code;
import std;
#else
#include "deepsuki/qqnt/util/qr_code.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <limits>
#include <utility>
#endif

namespace deepsuki::qqnt::util::qr_detail {
namespace {

std::vector<int> alignmentCenters(int version) {
    if (version <= 1) {
        return {};
    }
    const int size = version * 4 + 17;
    const int numAlign = version / 7 + 2;
    const int step = (numAlign == 2)
                         ? (size - 13)
                         : (((version * 4 + numAlign * 2 + 1) / (numAlign * 2 - 2)) * 2);
    std::vector<int> result(static_cast<std::size_t>(numAlign), 6);
    for (int i = numAlign - 1, pos = size - 7; i >= 1; --i, pos -= step) {
        result[static_cast<std::size_t>(i)] = pos;
    }
    return result;
}

class MatrixBuilder {
public:
    explicit MatrixBuilder(int version)
        : version_(version),
          size_(version * 4 + 17),
          modules_(static_cast<std::size_t>(size_ * size_), 0),
          isFunc_(static_cast<std::size_t>(size_ * size_), 0) {
        drawFunctionPatterns();
    }

    void drawCodewordsAndSelectMask(std::span<const std::uint8_t> codewords) {
        drawCodewords(codewords);

        int bestMask = 0;
        long bestPenalty = std::numeric_limits<long>::max();
        for (int mask = 0; mask < 8; ++mask) {
            applyMask(mask);
            drawFormatBits(mask);
            const long penalty = computePenalty();
            if (penalty < bestPenalty) {
                bestPenalty = penalty;
                bestMask = mask;
            }
            applyMask(mask);
        }

        applyMask(bestMask);
        drawFormatBits(bestMask);
    }

    std::vector<std::uint8_t> takeModules() { return std::move(modules_); }

private:
    void setFunc(int x, int y, bool dark) {
        if (x < 0 || x >= size_ || y < 0 || y >= size_) {
            return;
        }
        const std::size_t idx = static_cast<std::size_t>(y * size_ + x);
        modules_[idx] = dark ? 1U : 0U;
        isFunc_[idx] = 1U;
    }

    bool get(int x, int y) const noexcept {
        return modules_[static_cast<std::size_t>(y * size_ + x)] != 0;
    }

    void drawFinderPattern(int cx, int cy) {
        for (int dy = -4; dy <= 4; ++dy) {
            for (int dx = -4; dx <= 4; ++dx) {
                const int x = cx + dx;
                const int y = cy + dy;
                if (x < 0 || x >= size_ || y < 0 || y >= size_) {
                    continue;
                }
                const int dist = std::max(std::abs(dx), std::abs(dy));
                setFunc(x, y, dist != 2 && dist != 4);
            }
        }
    }

    void drawAlignmentPattern(int cx, int cy) {
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -2; dx <= 2; ++dx) {
                const int dist = std::max(std::abs(dx), std::abs(dy));
                setFunc(cx + dx, cy + dy, dist != 1);
            }
        }
    }

    void drawFormatBits(int mask) {
        const std::uint32_t data = (1U << 3) | static_cast<std::uint32_t>(mask);  // ECC L = 01
        std::uint32_t rem = data;
        for (int i = 0; i < 10; ++i) {
            rem = (rem << 1) ^ (((rem >> 9) & 1U) * 0x537U);
        }
        const std::uint32_t bits = ((data << 10) | rem) ^ 0x5412U;

        for (int i = 0; i <= 5; ++i) {
            setFunc(8, i, ((bits >> i) & 1U) != 0);
        }
        setFunc(8, 7, ((bits >> 6) & 1U) != 0);
        setFunc(8, 8, ((bits >> 7) & 1U) != 0);
        setFunc(7, 8, ((bits >> 8) & 1U) != 0);
        for (int i = 9; i < 15; ++i) {
            setFunc(14 - i, 8, ((bits >> i) & 1U) != 0);
        }

        for (int i = 0; i < 8; ++i) {
            setFunc(size_ - 1 - i, 8, ((bits >> i) & 1U) != 0);
        }
        for (int i = 8; i < 15; ++i) {
            setFunc(8, size_ - 15 + i, ((bits >> i) & 1U) != 0);
        }
        setFunc(8, size_ - 8, true);
    }

    void drawVersionBits() {
        if (version_ < 7) {
            return;
        }
        std::uint32_t rem = static_cast<std::uint32_t>(version_);
        for (int i = 0; i < 12; ++i) {
            rem = (rem << 1) ^ (((rem >> 11) & 1U) * 0x1F25U);
        }
        const std::uint32_t bits = (static_cast<std::uint32_t>(version_) << 12) | rem;
        for (int i = 0; i < 18; ++i) {
            const bool dark = ((bits >> i) & 1U) != 0;
            const int a = size_ - 11 + (i % 3);
            const int b = i / 3;
            setFunc(a, b, dark);
            setFunc(b, a, dark);
        }
    }

    void drawFunctionPatterns() {
        for (int i = 0; i < size_; ++i) {
            setFunc(6, i, (i % 2) == 0);
            setFunc(i, 6, (i % 2) == 0);
        }

        drawFinderPattern(3, 3);
        drawFinderPattern(size_ - 4, 3);
        drawFinderPattern(3, size_ - 4);

        const auto centers = alignmentCenters(version_);
        const int count = static_cast<int>(centers.size());
        for (int i = 0; i < count; ++i) {
            for (int j = 0; j < count; ++j) {
                const bool corner = (i == 0 && j == 0) ||
                                    (i == 0 && j == count - 1) ||
                                    (i == count - 1 && j == 0);
                if (!corner) {
                    drawAlignmentPattern(centers[static_cast<std::size_t>(i)],
                                         centers[static_cast<std::size_t>(j)]);
                }
            }
        }

        drawFormatBits(0);
        drawVersionBits();
    }

    void drawCodewords(std::span<const std::uint8_t> codewords) {
        std::size_t bitIndex = 0;
        const std::size_t totalBits = codewords.size() * 8;
        for (int right = size_ - 1; right >= 1; right -= 2) {
            if (right == 6) {
                --right;
            }
            for (int vert = 0; vert < size_; ++vert) {
                for (int j = 0; j < 2; ++j) {
                    const int x = right - j;
                    const bool upward = (((right + 1) & 2) == 0);
                    const int y = upward ? (size_ - 1 - vert) : vert;
                    const std::size_t idx = static_cast<std::size_t>(y * size_ + x);
                    if (isFunc_[idx] != 0) {
                        continue;
                    }
                    bool bit = false;
                    if (bitIndex < totalBits) {
                        bit = ((codewords[bitIndex >> 3] >> (7 - (bitIndex & 7U))) & 1U) != 0;
                        ++bitIndex;
                    }
                    modules_[idx] = bit ? 1U : 0U;
                }
            }
        }
    }

    void applyMask(int mask) {
        for (int y = 0; y < size_; ++y) {
            for (int x = 0; x < size_; ++x) {
                const std::size_t idx = static_cast<std::size_t>(y * size_ + x);
                if (isFunc_[idx] != 0) {
                    continue;
                }
                bool invert = false;
                switch (mask) {
                    case 0: invert = ((x + y) % 2) == 0; break;
                    case 1: invert = (y % 2) == 0; break;
                    case 2: invert = (x % 3) == 0; break;
                    case 3: invert = ((x + y) % 3) == 0; break;
                    case 4: invert = ((x / 3 + y / 2) % 2) == 0; break;
                    case 5: invert = ((x * y) % 2 + (x * y) % 3) == 0; break;
                    case 6: invert = (((x * y) % 2 + (x * y) % 3) % 2) == 0; break;
                    case 7: invert = (((x + y) % 2 + (x * y) % 3) % 2) == 0; break;
                    default: break;
                }
                if (invert) {
                    modules_[idx] ^= 1U;
                }
            }
        }
    }

    static int finderPenaltyTerminateAndCount(
        bool currentRunColor,
        int currentRunLength,
        std::array<int, 7>& hist,
        int gridSize) noexcept {
        auto push = [&](int v) {
            for (int k = 6; k >= 1; --k) {
                hist[static_cast<std::size_t>(k)] = hist[static_cast<std::size_t>(k - 1)];
            }
            hist[0] = v;
        };
        auto score = [&]() noexcept -> int {
            const int n = hist[1];
            const bool match = n > 0 && hist[2] == n && hist[3] == n * 3 &&
                               hist[4] == n && hist[5] == n;
            if (!match) {
                return 0;
            }
            int pts = 0;
            if (hist[0] >= n * 4) pts += 40;
            if (hist[6] >= n * 4) pts += 40;
            return pts;
        };

        if (currentRunColor) {
            push(currentRunLength);
            currentRunLength = 0;
        }
        currentRunLength += gridSize;
        push(currentRunLength);
        return score();
    }

    long computePenalty() const {
        long penalty = 0;

        // Rule N1 & N3: runs of >= 5 modules and finder-like 1:1:3:1:1 patterns
        for (int axis = 0; axis < 2; ++axis) {
            for (int y = 0; y < size_; ++y) {
                bool runColor = false;
                int runLen = 0;
                std::array<int, 7> hist{};
                auto pushHist = [&](int val) {
                    for (int k = 6; k >= 1; --k) {
                        hist[static_cast<std::size_t>(k)] = hist[static_cast<std::size_t>(k - 1)];
                    }
                    hist[0] = val;
                };
                for (int x = 0; x < size_; ++x) {
                    const bool color = (axis == 0) ? get(x, y) : get(y, x);
                    if (color == runColor) {
                        ++runLen;
                        if (runLen == 5) {
                            penalty += 3;
                        } else if (runLen > 5) {
                            ++penalty;
                        }
                    } else {
                        if (!runColor && hist[0] == 0 && hist[1] == 0) {
                            // First transition into dark: prepend virtual light quiet zone for N3.
                            runLen += size_;
                        }
                        pushHist(runLen);
                        if (color) {
                            // Light run finished; check pattern centered on hist[1..5]
                            const int n = hist[1];
                            if (n > 0 && hist[2] == n && hist[3] == n * 3 &&
                                hist[4] == n && hist[5] == n) {
                                if (hist[0] >= n * 4 || hist[6] >= n * 4) {
                                    penalty += 40;
                                }
                            }
                        }
                        runColor = color;
                        runLen = 1;
                    }
                }
                penalty += finderPenaltyTerminateAndCount(runColor, runLen, hist, size_);
            }
        }

        // Rule N2: 2x2 blocks of identical modules
        for (int y = 0; y < size_ - 1; ++y) {
            for (int x = 0; x < size_ - 1; ++x) {
                const bool c = get(x, y);
                if (c == get(x + 1, y) && c == get(x, y + 1) && c == get(x + 1, y + 1)) {
                    penalty += 3;
                }
            }
        }

        // Rule N4: balance of dark vs light modules
        long darkCount = 0;
        for (const std::uint8_t m : modules_) {
            if (m != 0) {
                ++darkCount;
            }
        }
        const long total = static_cast<long>(size_) * static_cast<long>(size_);
        const long diffPct = std::abs(darkCount * 20 - total * 10);
        const long steps = (diffPct + total - 1) / total;
        penalty += (steps > 0 ? steps - 1 : 0) * 10;
        return penalty;
    }

    int version_;
    int size_;
    std::vector<std::uint8_t> modules_;
    std::vector<std::uint8_t> isFunc_;
};

}  // namespace

std::vector<std::uint8_t> buildMatrix(int version, std::span<const std::uint8_t> codewords) {
    MatrixBuilder matrix(version);
    matrix.drawCodewordsAndSelectMask(codewords);
    return matrix.takeModules();
}

} // namespace deepsuki::qqnt::util::qr_detail
