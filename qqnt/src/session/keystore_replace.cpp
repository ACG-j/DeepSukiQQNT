module;
// MinGW's winnt.h can otherwise include stdlib.h inside extern "C".
#include <cstdlib>

#ifdef _WIN32
#include <windows.h>
#include <sddl.h>
#else
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>
#endif

module deepsuki.qqnt.session.keystore_replace;
import std;
import mcpplibs.mwrap.openssl;
using namespace mcpplibs::mwrap::openssl::macros;

namespace deepsuki::qqnt::session::detail {

std::expected<void, std::string> replaceState(
    const std::filesystem::path& dest, std::string_view bytes) {
    std::error_code ec;
    if (dest.has_parent_path()) {
        std::filesystem::create_directories(dest.parent_path(), ec);
        if (ec) return std::unexpected("could not create state directory");
    }
#ifdef _WIN32
    std::array<unsigned char, 16> random{};
    if (RAND_bytes(random.data(), static_cast<int>(random.size())) != 1)
        return std::unexpected("could not create temporary state file");
    std::wstring name = L".state-";
    for (const auto byte : random) {
        constexpr wchar_t digits[] = L"0123456789abcdef";
        name += digits[byte >> 4];
        name += digits[byte & 15];
    }
    const auto temp = dest.parent_path() / (name + L".tmp");
    // Restrict the file at creation, before the first byte is written.
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:P(A;;FA;;;OW)(A;;FA;;;SY)", SDDL_REVISION_1, &descriptor, nullptr))
        return std::unexpected("could not protect temporary state file");
    SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), descriptor, FALSE};
    const HANDLE handle = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, &attributes,
                                      CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    LocalFree(descriptor);
    if (handle == INVALID_HANDLE_VALUE)
        return std::unexpected("could not create temporary state file");
    while (!bytes.empty()) {
        DWORD count = 0;
        const auto chunk = static_cast<DWORD>(std::min<std::size_t>(bytes.size(), 65536));
        if (!WriteFile(handle, bytes.data(), chunk, &count, nullptr) || count == 0) break;
        bytes.remove_prefix(count);
    }
    const bool flushed = bytes.empty() && FlushFileBuffers(handle);
    const bool closed = CloseHandle(handle) != FALSE;
    if (!flushed || !closed ||
        !MoveFileExW(temp.c_str(), dest.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temp.c_str());
        return std::unexpected("could not commit state file");
    }
#else
    const auto directory = dest.has_parent_path() ? dest.parent_path() : std::filesystem::path(".");
    auto temp = (directory / ".state-XXXXXX").string();
    const int fd = ::mkstemp(temp.data());  // exclusive, owner read/write only
    if (fd < 0) return std::unexpected("could not create temporary state file");
    while (!bytes.empty()) {
        const auto count = ::write(fd, bytes.data(), std::min<std::size_t>(bytes.size(), 65536));
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) break;
        bytes.remove_prefix(static_cast<std::size_t>(count));
    }
    const bool flushed = bytes.empty() && ::fsync(fd) == 0;
    const bool closed = ::close(fd) == 0;
    if (!flushed || !closed || ::rename(temp.c_str(), dest.c_str()) != 0) {
        ::unlink(temp.c_str());
        return std::unexpected("could not commit state file");
    }
    // The replacement is committed. Some filesystems cannot sync directories;
    // try for crash durability without reporting the already committed save as failed.
    const int dir = ::open(directory.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (dir >= 0) {
        (void)::fsync(dir);
        (void)::close(dir);
    }
#endif
    return {};
}

} // namespace deepsuki::qqnt::session::detail
