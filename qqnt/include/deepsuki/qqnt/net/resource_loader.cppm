module;
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"
#include <cstdint>
#include <expected>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

export module deepsuki.qqnt.net.resource_loader;
import deepsuki.qqnt.net.http;

export namespace deepsuki::qqnt::net {

using ResourceResult = std::expected<std::vector<std::uint8_t>, std::string>;

[[nodiscard]] std::size_t maxResourceBytes();
[[nodiscard]] bool isLocalResourcePathAllowed(std::string_view path);
[[nodiscard]] ResourceResult decodeResourceBase64(std::string_view input);
// Decode file URIs before taking the last path component. Other references stay literal.
[[nodiscard]] std::string resourceBaseName(std::string_view ref);
void loadResource(trantor::EventLoop* loop, const std::string& ref,
                  std::function<void(ResourceResult)> callback,
                  HttpProxy proxy = {});

} // namespace deepsuki::qqnt::net
