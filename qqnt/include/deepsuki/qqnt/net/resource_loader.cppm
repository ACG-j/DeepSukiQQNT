module;
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

export module deepsuki.qqnt.net.resource_loader;
import deepsuki.qqnt.crypto.hash;
import deepsuki.qqnt.net.http;

export namespace deepsuki::qqnt::net {

using ResourceResult = std::expected<std::vector<std::uint8_t>, std::string>;
using FileHashResult = std::expected<crypto::FileHashes, std::string>;

[[nodiscard]] std::size_t maxResourceBytes();
[[nodiscard]] bool isLocalResourcePathAllowed(std::string_view path);
// Resolves file:// and local paths against the sandbox rules without a 100 MiB read limit.
// Returns std::nullopt for http(s):// and base64:// URIs.
[[nodiscard]] std::expected<std::optional<std::filesystem::path>, std::string>
resolveLocalResourceFile(std::string_view ref);
[[nodiscard]] ResourceResult decodeResourceBase64(std::string_view input);
// Decode file URIs before taking the last path component. Other references stay literal.
[[nodiscard]] std::string resourceBaseName(std::string_view ref);
void loadResource(trantor::EventLoop* loop, const std::string& ref,
                  std::function<void(ResourceResult)> callback,
                  HttpProxy proxy = {});
void hashResourceFile(trantor::EventLoop* loop, std::filesystem::path path,
                      std::function<void(FileHashResult)> callback);

} // namespace deepsuki::qqnt::net
