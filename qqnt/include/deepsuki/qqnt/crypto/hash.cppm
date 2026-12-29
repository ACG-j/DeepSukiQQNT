export module deepsuki.qqnt.crypto.hash;
import std;

export namespace deepsuki::qqnt::crypto {

std::array<std::uint8_t, 16> md5(std::span<const std::uint8_t> data);
std::array<std::uint8_t, 20> sha1(std::span<const std::uint8_t> data);

// QQ group-file sample digest: SHA-1 over the whole file when it is at most
// 30 MiB, otherwise over the head, middle and tail 10 MiB slices, with the
// file length appended as a little-endian int64.
std::array<std::uint8_t, 20> triSha1(std::span<const std::uint8_t> data);

struct FileHashes {
    std::uint64_t size{0};
    std::array<std::uint8_t, 16> md5{};
    std::array<std::uint8_t, 20> sha1{};
    std::array<std::uint8_t, 16> md5First10m{};
    std::array<std::uint8_t, 20> triSha1{};
};

// Streaming disk hash helper: avoids loading the whole file into memory.
[[nodiscard]] std::expected<FileHashes, std::string> hashFile(const std::filesystem::path& path);

} // namespace deepsuki::qqnt::crypto
