module deepsuki.qqnt.sign.whitelist;
import std;

namespace deepsuki::qqnt::sign {
namespace detail {

void appendWhitelistPart1(std::vector<std::string_view>& entries);
void appendWhitelistPart2(std::vector<std::string_view>& entries);
void appendWhitelistPart3(std::vector<std::string_view>& entries);

}  // namespace detail
namespace {

const std::unordered_set<std::string_view>& whitelistSet() {
    static const auto kSet = [] {
        std::vector<std::string_view> entries;
        detail::appendWhitelistPart1(entries);
        detail::appendWhitelistPart2(entries);
        detail::appendWhitelistPart3(entries);
        return std::unordered_set<std::string_view>(entries.begin(), entries.end());
    }();
    return kSet;
}

}  // namespace

bool isWhitelistedCommand(std::string_view cmd) noexcept {
    return whitelistSet().contains(cmd);
}

}  // namespace deepsuki::qqnt::sign
