module;
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

export module deepsuki.qqnt.session.keystore_replace;

export namespace deepsuki::qqnt::session::detail {

// Stage the complete file next to its destination. Never unlink the old
// state on failure, and never follow or truncate a pre-existing .tmp file.
std::expected<void, std::string> replaceState(
    const std::filesystem::path& dest, std::string_view bytes);

} // namespace deepsuki::qqnt::session::detail
