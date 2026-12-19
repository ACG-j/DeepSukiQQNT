#ifdef DEEPSUKI_QQNT_MODULES
module;
#endif
#include <trantor/net/TcpConnection.h>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#ifdef DEEPSUKI_QQNT_MODULES
export module deepsuki.qqnt.net.websocket;

export
#endif
namespace deepsuki::qqnt::net {

[[nodiscard]] std::string computeWsAcceptKey(std::string_view clientKey);
[[nodiscard]] std::vector<uint8_t> encodeWsFrame(
    uint8_t opcode,
    std::span<const uint8_t> payload,
    bool mask);
void sendWsText(const trantor::TcpConnectionPtr& conn, std::string_view text, bool mask = false);
void sendWsPong(
    const trantor::TcpConnectionPtr& conn,
    std::span<const uint8_t> payload,
    bool mask = false);
void sendWsClose(const trantor::TcpConnectionPtr& conn, bool mask = false);

struct WsReaderState {
    bool hasPartial{false};
    uint8_t partialOpcode{0};
    std::vector<uint8_t> fragmentBuf;
};

void drainWsFrames(
    const trantor::TcpConnectionPtr& conn,
    std::string& buf,
    WsReaderState& state,
    bool maskOutgoing,
    const std::function<void(std::string_view)>& onTextFrame);

}  // namespace deepsuki::qqnt::net
