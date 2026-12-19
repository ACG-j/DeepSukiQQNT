#ifdef DEEPSUKI_QQNT_MODULES
module;
#else
#include "deepsuki/qqnt/net/websocket.hpp"
#include "deepsuki/qqnt/net/http.hpp"
#include <algorithm>
#include <array>
#endif
#include <trantor/net/TcpConnection.h>
#include <openssl/rand.h>
#include <openssl/sha.h>

#ifdef DEEPSUKI_QQNT_MODULES
module deepsuki.qqnt.net.websocket;
import std;
import deepsuki.qqnt.net.http;
#endif

namespace deepsuki::qqnt::net {
namespace {

constexpr std::string_view kWsMagicGuid = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
constexpr size_t kMaxWsFrameBytes = 8 * 1024 * 1024;

}  // namespace

std::string computeWsAcceptKey(std::string_view clientKey) {
    std::string concat;
    concat.reserve(clientKey.size() + kWsMagicGuid.size());
    concat.append(clientKey);
    concat.append(kWsMagicGuid);

    std::array<uint8_t, SHA_DIGEST_LENGTH> digest{};
    SHA1(reinterpret_cast<const unsigned char*>(concat.data()), concat.size(), digest.data());
    return base64Encode(digest);
}

std::vector<uint8_t> encodeWsFrame(uint8_t opcode, std::span<const uint8_t> payload, bool mask) {
    std::vector<uint8_t> out;
    out.reserve(payload.size() + 14);
    out.push_back(static_cast<uint8_t>(0x80U | (opcode & 0x0FU)));

    const uint8_t maskBit = mask ? 0x80U : 0x00U;
    if (payload.size() < 126) {
        out.push_back(static_cast<uint8_t>(maskBit | payload.size()));
    } else if (payload.size() <= 0xFFFFU) {
        out.push_back(static_cast<uint8_t>(maskBit | 126U));
        out.push_back(static_cast<uint8_t>((payload.size() >> 8) & 0xFFU));
        out.push_back(static_cast<uint8_t>(payload.size() & 0xFFU));
    } else {
        out.push_back(static_cast<uint8_t>(maskBit | 127U));
        const uint64_t len64 = payload.size();
        for (int shift = 56; shift >= 0; shift -= 8) {
            out.push_back(static_cast<uint8_t>((len64 >> shift) & 0xFFU));
        }
    }

    if (mask) {
        std::array<uint8_t, 4> maskKey{};
        if (RAND_bytes(maskKey.data(), static_cast<int>(maskKey.size())) != 1) {
            maskKey = {0x12, 0x34, 0x56, 0x78};
        }
        out.insert(out.end(), maskKey.begin(), maskKey.end());
        for (size_t i = 0; i < payload.size(); ++i) {
            out.push_back(payload[i] ^ maskKey[i & 3U]);
        }
    } else {
        out.insert(out.end(), payload.begin(), payload.end());
    }
    return out;
}

void sendWsText(const trantor::TcpConnectionPtr& conn, std::string_view text, bool mask) {
    if (!conn || !conn->connected()) {
        return;
    }
    const std::span<const uint8_t> bytes(reinterpret_cast<const uint8_t*>(text.data()), text.size());
    auto frame = encodeWsFrame(0x01U, bytes, mask);
    conn->send(reinterpret_cast<const char*>(frame.data()), frame.size());
}

void sendWsPong(
    const trantor::TcpConnectionPtr& conn,
    std::span<const uint8_t> payload,
    bool mask) {
    if (!conn || !conn->connected()) {
        return;
    }
    auto frame = encodeWsFrame(0x0AU, payload, mask);
    conn->send(reinterpret_cast<const char*>(frame.data()), frame.size());
}

void sendWsClose(const trantor::TcpConnectionPtr& conn, bool mask) {
    if (!conn || !conn->connected()) {
        return;
    }
    auto frame = encodeWsFrame(0x08U, {}, mask);
    conn->send(reinterpret_cast<const char*>(frame.data()), frame.size());
}

void drainWsFrames(
    const trantor::TcpConnectionPtr& conn,
    std::string& buf,
    WsReaderState& state,
    bool maskOutgoing,
    const std::function<void(std::string_view)>& onTextFrame) {
    while (buf.size() >= 2) {
        const uint8_t b0 = static_cast<uint8_t>(buf[0]);
        const uint8_t b1 = static_cast<uint8_t>(buf[1]);
        const bool fin = (b0 & 0x80U) != 0;
        const uint8_t opcode = b0 & 0x0FU;
        const bool masked = (b1 & 0x80U) != 0;
        uint64_t payloadLen = b1 & 0x7FU;

        size_t headerSize = 2;
        if (payloadLen == 126) {
            if (buf.size() < 4) return;
            payloadLen = (static_cast<uint64_t>(static_cast<uint8_t>(buf[2])) << 8) |
                         static_cast<uint8_t>(buf[3]);
            headerSize = 4;
        } else if (payloadLen == 127) {
            if (buf.size() < 10) return;
            payloadLen = 0;
            for (size_t i = 0; i < 8; ++i) {
                payloadLen = (payloadLen << 8) | static_cast<uint8_t>(buf[2 + i]);
            }
            headerSize = 10;
        }

        if (payloadLen > kMaxWsFrameBytes) {
            sendWsClose(conn, maskOutgoing);
            conn->shutdown();
            buf.clear();
            return;
        }

        if (masked) {
            headerSize += 4;
        }
        if (buf.size() < headerSize + payloadLen) {
            return;
        }

        std::array<uint8_t, 4> maskKey{};
        if (masked) {
            for (size_t i = 0; i < 4; ++i) {
                maskKey[i] = static_cast<uint8_t>(buf[headerSize - 4 + i]);
            }
        }

        std::vector<uint8_t> framePayload(static_cast<size_t>(payloadLen));
        for (size_t i = 0; i < payloadLen; ++i) {
            const uint8_t raw = static_cast<uint8_t>(buf[headerSize + i]);
            framePayload[i] = masked ? static_cast<uint8_t>(raw ^ maskKey[i & 3U]) : raw;
        }
        buf.erase(0, headerSize + static_cast<size_t>(payloadLen));

        if (opcode == 0x08U) {
            sendWsClose(conn, maskOutgoing);
            conn->shutdown();
            return;
        }
        if (opcode == 0x09U) {
            sendWsPong(conn, framePayload, maskOutgoing);
            continue;
        }
        if (opcode == 0x0AU) {
            continue;
        }

        if (opcode == 0x01U || opcode == 0x02U) {
            if (fin) {
                if (opcode == 0x01U && onTextFrame) {
                    onTextFrame(std::string_view(
                        reinterpret_cast<const char*>(framePayload.data()),
                        framePayload.size()));
                }
            } else {
                state.hasPartial = true;
                state.partialOpcode = opcode;
                state.fragmentBuf = std::move(framePayload);
            }
        } else if (opcode == 0x00U && state.hasPartial) {
            if (state.fragmentBuf.size() + framePayload.size() > kMaxWsFrameBytes) {
                sendWsClose(conn, maskOutgoing);
                conn->shutdown();
                return;
            }
            state.fragmentBuf.insert(state.fragmentBuf.end(), framePayload.begin(), framePayload.end());
            if (fin) {
                auto complete = std::move(state.fragmentBuf);
                state.fragmentBuf.clear();
                state.hasPartial = false;
                if (state.partialOpcode == 0x01U && onTextFrame) {
                    onTextFrame(std::string_view(
                        reinterpret_cast<const char*>(complete.data()),
                        complete.size()));
                }
            }
        }
    }
}

}  // namespace deepsuki::qqnt::net
