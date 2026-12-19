module;
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

export module deepsuki.qqnt.protocol.group_at_all_quota;

export namespace deepsuki::qqnt::protocol {

struct GroupAtAllRemain {
    bool canAtAll{false};
    std::uint32_t remainForUin{0};
    std::uint32_t remainForGroup{0};
};

[[nodiscard]] std::vector<std::uint8_t> buildGroupAtAllRemainOidb(
    std::uint64_t selfUin,
    std::uint64_t groupUin);
[[nodiscard]] std::expected<GroupAtAllRemain, std::string> parseGroupAtAllRemainOidb(
    std::span<const std::uint8_t> payload);

}  // namespace deepsuki::qqnt::protocol
