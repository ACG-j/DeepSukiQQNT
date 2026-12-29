module;
#include <algorithm>
#include <charconv>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

export module deepsuki.qqnt.net.http_response_reader;
import deepsuki.qqnt.net.http;

export namespace deepsuki::qqnt::net::detail {

// One HTTP/1.x response, no pooling or pipelining. Keep metadata separate
// from binary payloads; limit both before appending. RFC 9112 sections 6–8.
class HttpResponseReader {
public:
    using Result = std::expected<std::optional<AsyncHttpResponse>, std::string>;

    explicit HttpResponseReader(std::size_t limit, bool head = false)
        : limit_(limit), head_(head) {}

    // An empty optional means "need more bytes". Errors and values are terminal.
    Result feed(std::string_view bytes, bool eof = false) {
        while (!bytes.empty() && phase_ != Phase::done) {
            if (phase_ == Phase::fixed || phase_ == Phase::chunk || phase_ == Phase::untilClose) {
                const auto count = phase_ == Phase::untilClose ? bytes.size() : std::min(bytes.size(), remaining_);
                if (count > limit_ - response_.body.size()) return fail("HTTP body exceeds the size limit");
                response_.body.append(bytes.data(), count);
                bytes.remove_prefix(count);
                if (phase_ != Phase::untilClose && (remaining_ -= count) == 0) {
                    phase_ = phase_ == Phase::fixed ? Phase::done : Phase::chunkEnd;
                }
                continue;
            }

            const auto newline = bytes.find('\n');
            const auto count = newline == bytes.npos ? bytes.size() : newline + 1;
            if (phase_ == Phase::chunkSize || phase_ == Phase::chunkEnd) {
                if (count > 8192 - line_.size()) return fail("HTTP chunk line exceeds the size limit");
            } else {
                if (count > metadataLeft_) return fail("HTTP headers exceed the size limit");
                metadataLeft_ -= count;
            }
            line_.append(bytes.data(), count);
            bytes.remove_prefix(count);
            if (newline == bytes.npos) break;
            if (!line_.ends_with("\r\n")) return fail("HTTP line is not CRLF terminated");
            line_.resize(line_.size() - 2);
            if (const auto* error = consumeLine(line_)) return fail(error);
            line_.clear();
        }
        if (eof && phase_ == Phase::untilClose) phase_ = Phase::done;
        if (phase_ == Phase::done) {
            if (!bytes.empty()) return fail("Unexpected bytes after HTTP response");
            response_.keepAlive = !eof && !connectionClose_ && (http11_ || connectionKeepAlive_) && !untilClose_;
            response_.explicitKeepAlive = !eof && !connectionClose_ && connectionKeepAlive_ && !untilClose_;
            return std::move(response_);
        }
        if (eof) return fail("HTTP connection closed before a complete response");
        return std::nullopt;
    }

private:
    enum class Phase { status, headers, fixed, untilClose, chunkSize, chunk, chunkEnd, trailers, done };
    Phase phase_{Phase::status};
    std::size_t limit_;
    bool head_;
    bool http11_{false};
    bool chunked_{false};
    bool untilClose_{false};
    bool connectionClose_{false};
    bool connectionKeepAlive_{false};
    std::optional<std::size_t> length_;
    std::size_t metadataLeft_{65536};
    std::size_t remaining_{0};
    AsyncHttpResponse response_;
    std::string line_;

    static Result fail(const char* message) { return std::unexpected(std::string(message)); }

    static bool parseSize(std::string_view value, int base, std::size_t& out) {
        if (value.empty()) return false;
        const auto* end = value.data() + value.size();
        auto [ptr, ec] = std::from_chars(value.data(), end, out, base);
        return ec == std::errc{} && ptr == end;
    }

    const char* consumeLine(std::string_view line) {
        for (unsigned char ch : line) {
            if ((ch < 32 && ch != '\t') || ch == 127) return "Invalid HTTP control character";
        }
        if (phase_ == Phase::status) {
            http11_ = line.starts_with("HTTP/1.1 ");
            std::size_t status = 0;
            if ((!http11_ && !line.starts_with("HTTP/1.0 ")) ||
                line.size() < 12 || (line.size() > 12 && line[12] != ' ') ||
                !parseSize(line.substr(9, 3), 10, status) || status < 100 || status > 599 || status == 101) {
                return "Invalid or unsupported HTTP status";
            }
            response_.status = static_cast<int>(status);
            phase_ = Phase::headers;
            return nullptr;
        }
        if (phase_ == Phase::chunkEnd) {
            if (!line.empty()) return "Invalid HTTP chunk terminator";
            phase_ = Phase::chunkSize;
            return nullptr;
        }
        if (phase_ == Phase::chunkSize) {
            const auto size = line.substr(0, line.find(';'));
            if (!parseSize(size, 16, remaining_)) return "Invalid HTTP chunk size";
            if (remaining_ > limit_ - response_.body.size()) return "HTTP body exceeds the size limit";
            phase_ = remaining_ == 0 ? Phase::trailers : Phase::chunk;
            return nullptr;
        }
        if (line.empty()) {
            if (phase_ == Phase::trailers) {
                phase_ = Phase::done;
            } else if (response_.status < 200) {
                if (chunked_ || length_) return "Invalid informational HTTP response";
                phase_ = Phase::status;
            } else if (head_ || response_.status == 204 || response_.status == 304) {
                phase_ = Phase::done;
            } else if (chunked_) {
                phase_ = Phase::chunkSize;
            } else if (length_) {
                if (*length_ > limit_) return "HTTP body exceeds the size limit";
                remaining_ = *length_;
                phase_ = remaining_ == 0 ? Phase::done : Phase::fixed;
            } else {
                untilClose_ = true;
                phase_ = Phase::untilClose;
            }
            return nullptr;
        }
        const auto colon = line.find(':');
        if (colon == line.npos || colon == 0) return "Invalid HTTP header";
        const auto name = toLowerAscii(line.substr(0, colon));
        if (name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789!#$%&'*+-.^_\x60|~") != name.npos)
            return "Invalid HTTP field name";
        if (name == "content-length") {
            const auto value = trimAscii(line.substr(colon + 1));
            std::size_t length = 0;
            if (phase_ == Phase::trailers || chunked_ || !parseSize(value, 10, length) ||
                (length_ && *length_ != length)) return "Invalid HTTP Content-Length";
            length_ = length;
        } else if (name == "transfer-encoding") {
            if (phase_ == Phase::trailers || !http11_ || length_ || chunked_ ||
                toLowerAscii(trimAscii(line.substr(colon + 1))) != "chunked")
                return "Unsupported or ambiguous HTTP Transfer-Encoding";
            chunked_ = true;
        } else if (name == "location" && phase_ == Phase::headers) {
            response_.location = trimAscii(line.substr(colon + 1));
        } else if (name == "content-disposition" && phase_ == Phase::headers) {
            response_.contentDisposition = trimAscii(line.substr(colon + 1));
        } else if (name == "connection" && phase_ == Phase::headers) {
            const auto value = toLowerAscii(trimAscii(line.substr(colon + 1)));
            if (value.find("close") != std::string::npos) {
                connectionClose_ = true;
            }
            if (value.find("keep-alive") != std::string::npos) {
                connectionKeepAlive_ = true;
            }
        }
        return nullptr;
    }
};

} // namespace deepsuki::qqnt::net::detail
