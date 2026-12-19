export module deepsuki.qqnt.protocol.group_fs_ack;
import std;

export namespace deepsuki::qqnt::protocol::group_fs_ack {

struct FileAck {
    std::int64_t code{0};
    std::string message;
};

// Decode the inner business status (not the enclosing OIDB status).
[[nodiscard]] FileAck readFileAck(std::span<const std::uint8_t> body);

}  // namespace deepsuki::qqnt::protocol::group_fs_ack
