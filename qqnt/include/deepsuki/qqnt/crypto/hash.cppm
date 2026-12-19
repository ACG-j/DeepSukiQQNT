#ifndef DEEPSUKI_QQNT_MODULES
#include <array>
#include <cstdint>
#include <span>
#else
export module deepsuki.qqnt.crypto.hash;
import std;

export
#endif
namespace deepsuki::qqnt::crypto {

std::array<std::uint8_t, 16> md5(std::span<const std::uint8_t> data);
std::array<std::uint8_t, 20> sha1(std::span<const std::uint8_t> data);

// QQ group-file sample digest: SHA-1 over the whole file when it is at most
// 30 MiB, otherwise over the head, middle and tail 10 MiB slices, with the
// file length appended as a little-endian int64.
std::array<std::uint8_t, 20> triSha1(std::span<const std::uint8_t> data);

} // namespace deepsuki::qqnt::crypto
