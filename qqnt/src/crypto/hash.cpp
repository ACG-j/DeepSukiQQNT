module;
// Include before OpenSSL can pull in stdlib.h under C linkage.
#include <cstdlib>

module deepsuki.qqnt.crypto.hash;
import std;
import mcpplibs.mwrap.openssl;
using namespace mcpplibs::mwrap::openssl::macros;

namespace deepsuki::qqnt::crypto {
namespace {

template <std::size_t N>
std::array<std::uint8_t, N> digest(const EVP_MD* algorithm, std::span<const std::uint8_t> data) {
    std::array<std::uint8_t, N> out{};
    unsigned int len = 0;
    EVP_Digest(data.data(), data.size(), out.data(), &len, algorithm, nullptr);
    return out;
}

void appendLe64(std::vector<std::uint8_t>& out, std::uint64_t value) {
    for (int i = 0; i < 8; ++i) {
        out.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xffU));
    }
}

} // namespace

std::array<std::uint8_t, 16> md5(std::span<const std::uint8_t> data) {
    return digest<16>(EVP_md5(), data);
}

std::array<std::uint8_t, 20> sha1(std::span<const std::uint8_t> data) {
    return digest<20>(EVP_sha1(), data);
}

std::array<std::uint8_t, 20> triSha1(std::span<const std::uint8_t> data) {
    constexpr std::size_t kSlice = 10U * 1024U * 1024U;
    constexpr std::size_t kWindow = 30U * 1024U * 1024U;
    std::vector<std::uint8_t> sample;
    if (data.size() <= kWindow) {
        sample.assign(data.begin(), data.end());
    } else {
        sample.reserve(kWindow);
        sample.insert(sample.end(), data.begin(), data.begin() + static_cast<std::ptrdiff_t>(kSlice));
        const std::size_t mid = data.size() / 2 - kSlice / 2;
        sample.insert(sample.end(), data.begin() + static_cast<std::ptrdiff_t>(mid),
                      data.begin() + static_cast<std::ptrdiff_t>(mid + kSlice));
        sample.insert(sample.end(), data.end() - static_cast<std::ptrdiff_t>(kSlice), data.end());
    }
    appendLe64(sample, static_cast<std::uint64_t>(data.size()));
    return sha1(sample);
}

std::expected<FileHashes, std::string> hashFile(const std::filesystem::path& path) {
    constexpr std::uint64_t kMd5First10m = 0x98A000U;
    constexpr std::uint64_t kSlice = 10U * 1024U * 1024U;
    constexpr std::uint64_t kWindow = 30U * 1024U * 1024U;
    constexpr std::size_t kBufSize = 64U * 1024U;

    std::error_code ec;
    const std::uint64_t fileSize = std::filesystem::file_size(path, ec);
    if (ec) {
        return std::unexpected("failed to stat file: " + ec.message());
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return std::unexpected("failed to open file for hashing");
    }

    struct CtxDeleter {
        void operator()(EVP_MD_CTX* ctx) const noexcept {
            if (ctx) EVP_MD_CTX_free(ctx);
        }
    };
    using MdCtx = std::unique_ptr<EVP_MD_CTX, CtxDeleter>;

    MdCtx md5Ctx(EVP_MD_CTX_new());
    MdCtx sha1Ctx(EVP_MD_CTX_new());
    MdCtx md510Ctx(EVP_MD_CTX_new());
    MdCtx triCtx(EVP_MD_CTX_new());
    if (!md5Ctx || !sha1Ctx || !md510Ctx || !triCtx ||
        EVP_DigestInit_ex(md5Ctx.get(), EVP_md5(), nullptr) != 1 ||
        EVP_DigestInit_ex(sha1Ctx.get(), EVP_sha1(), nullptr) != 1 ||
        EVP_DigestInit_ex(md510Ctx.get(), EVP_md5(), nullptr) != 1 ||
        EVP_DigestInit_ex(triCtx.get(), EVP_sha1(), nullptr) != 1) {
        return std::unexpected("failed to initialize OpenSSL digest contexts");
    }

    std::vector<char> buf(kBufSize);
    std::uint64_t total = 0;
    while (in) {
        in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        const auto got = static_cast<std::size_t>(in.gcount());
        if (got == 0) break;
        if (EVP_DigestUpdate(md5Ctx.get(), buf.data(), got) != 1 ||
            EVP_DigestUpdate(sha1Ctx.get(), buf.data(), got) != 1) {
            return std::unexpected("failed to update digest");
        }
        if (total < kMd5First10m) {
            const std::size_t take = static_cast<std::size_t>(std::min<std::uint64_t>(got, kMd5First10m - total));
            if (EVP_DigestUpdate(md510Ctx.get(), buf.data(), take) != 1) {
                return std::unexpected("failed to update md5_10m digest");
            }
        }
        if (fileSize <= kWindow && EVP_DigestUpdate(triCtx.get(), buf.data(), got) != 1) {
            return std::unexpected("failed to update triSha1 digest");
        }
        total += got;
    }
    if (!in.eof() && in.fail()) {
        return std::unexpected("failed while reading file for hashing");
    }

    if (fileSize > kWindow) {
        auto feedSlice = [&](std::uint64_t offset) -> bool {
            in.clear();
            in.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
            if (!in) return false;
            std::uint64_t rem = kSlice;
            while (rem > 0) {
                const auto want = static_cast<std::streamsize>(std::min<std::uint64_t>(rem, buf.size()));
                in.read(buf.data(), want);
                const auto got = static_cast<std::size_t>(in.gcount());
                if (got == 0 || EVP_DigestUpdate(triCtx.get(), buf.data(), got) != 1) return false;
                rem -= got;
            }
            return true;
        };
        const std::uint64_t mid = fileSize / 2 - kSlice / 2;
        if (!feedSlice(0) || !feedSlice(mid) || !feedSlice(fileSize - kSlice)) {
            return std::unexpected("failed while reading triSha1 sample slices");
        }
    }

    std::vector<std::uint8_t> lenBytes;
    appendLe64(lenBytes, total);
    if (EVP_DigestUpdate(triCtx.get(), lenBytes.data(), lenBytes.size()) != 1) {
        return std::unexpected("failed to finalize triSha1 length");
    }

    FileHashes out;
    out.size = total;
    unsigned int len = 0;
    if (EVP_DigestFinal_ex(md5Ctx.get(), out.md5.data(), &len) != 1 ||
        EVP_DigestFinal_ex(sha1Ctx.get(), out.sha1.data(), &len) != 1 ||
        EVP_DigestFinal_ex(md510Ctx.get(), out.md5First10m.data(), &len) != 1 ||
        EVP_DigestFinal_ex(triCtx.get(), out.triSha1.data(), &len) != 1) {
        return std::unexpected("failed to finalize OpenSSL digests");
    }
    return out;
}

} // namespace deepsuki::qqnt::crypto
