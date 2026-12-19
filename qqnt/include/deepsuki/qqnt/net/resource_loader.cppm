module;
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"
#include <cstdint>
#include <expected>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

export module deepsuki.qqnt.net.resource_loader;

export namespace deepsuki::qqnt::net {

using ResourceResult = std::expected<std::vector<std::uint8_t>, std::string>;

[[nodiscard]] ResourceResult decodeResourceBase64(std::string_view input);
void loadResource(trantor::EventLoop* loop, const std::string& ref,
                  std::function<void(ResourceResult)> callback);

} // namespace deepsuki::qqnt::net
