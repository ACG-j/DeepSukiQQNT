module;

#ifndef _WIN32
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

module deepsuki.qqnt.net.resource_loader;
import std;
import mcpplibs.mwrap.trantor;
import deepsuki.qqnt.net.async_http;

namespace deepsuki::qqnt::net {
namespace {

constexpr std::size_t kDefaultMaxResourceMiB = 100U;
constexpr std::size_t kMinResourceMiB = 1U;
constexpr std::size_t kMaxResourceMiB = 1024U;
constexpr std::size_t kBytesPerMiB = 1024U * 1024U;

std::size_t parseMaxResourceMiB() {
    const char* env = std::getenv("DEEPSUKI_MAX_RESOURCE_MIB");
    if (!env || *env == '\0') return kDefaultMaxResourceMiB;
    std::string_view view(env);
    std::size_t value = 0;
    const auto [ptr, ec] = std::from_chars(view.data(), view.data() + view.size(), value);
    if (ec != std::errc{} || ptr != view.data() + view.size()) {
        return kDefaultMaxResourceMiB;
    }
    return std::clamp(value, kMinResourceMiB, kMaxResourceMiB);
}

std::string sizeLimitError(std::size_t maxBytes) {
    return "resource exceeds " + std::to_string(maxBytes / kBytesPerMiB) + " MiB";
}

bool isSensitiveRuntimeFile(const std::filesystem::path& p) {
    std::string name = p.filename().string();
    for (char& ch : name) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + ('a' - 'A'));
    }
    if (name == "keystore.json" || name == ".env" || name == ".env.stack" ||
        name == "admin_password" || name == "device.json") {
        return true;
    }
    if (name == "config.json") {
        std::string parent = p.parent_path().filename().string();
        for (char& ch : parent) {
            if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + ('a' - 'A'));
        }
        if (parent == "data") {
            return true;
        }
    }
    return false;
}

bool isPathWithinDir(const std::filesystem::path& candidate, const std::filesystem::path& root) {
    auto cit = candidate.begin();
    auto rit = root.begin();
    for (; rit != root.end(); ++rit, ++cit) {
        if (cit == candidate.end() || *cit != *rit) return false;
    }
    return true;
}

bool checkAllowedLocalDirs(const std::filesystem::path& canonical) {
    const char* env = std::getenv("DEEPSUKI_ALLOWED_LOCAL_DIRS");
    if (!env || *env == '\0') return true;
#ifdef _WIN32
    constexpr char kSep = ';';
#else
    constexpr char kSep = ':';
#endif
    std::string_view remaining(env);
    bool hasAny = false;
    while (!remaining.empty()) {
        const auto pos = remaining.find(kSep);
        const auto token = remaining.substr(0, pos);
        if (pos == std::string_view::npos) {
            remaining = {};
        } else {
            remaining.remove_prefix(pos + 1);
        }
        if (token.empty()) continue;
        hasAny = true;
        std::error_code ec;
        auto root = std::filesystem::weakly_canonical(std::filesystem::path(token), ec);
        if (ec) continue;
        if (isPathWithinDir(canonical, root)) return true;
    }
    return !hasAny;
}

int digit(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

constexpr std::string_view kFileScheme = "file://";

std::optional<std::string> decodeFileUriPath(std::string_view ref) {
    if (ref.contains('\0')) return std::nullopt;
    ref.remove_prefix(kFileScheme.size());

    // Decode URI bytes once. A literal '+' is part of the filename.
    std::string path;
    path.reserve(ref.size());
    while (!ref.empty()) {
        if (ref.front() == '%' && ref.size() >= 3) {
            unsigned byte = 0;
            const auto end = ref.data() + 3;
            const auto parsed = std::from_chars(ref.data() + 1, end, byte, 16);
            if (parsed.ec == std::errc{} && parsed.ptr == end) {
                if (byte == 0) return std::nullopt;
                path.push_back(static_cast<char>(byte));
                ref.remove_prefix(3);
                continue;
            }
        }
        path.push_back(ref.front());
        ref.remove_prefix(1);
    }
    return path;
}

std::optional<std::filesystem::path> localResourcePath(std::string_view ref) {
    try {
        if (!ref.starts_with(kFileScheme)) {
            if (ref.contains('\0')) return std::nullopt;
            return std::filesystem::path(ref);
        }
        auto path = decodeFileUriPath(ref);
        if (!path) return std::nullopt;
#ifdef _WIN32
        if (path->size() >= 3 && path->front() == '/' && (*path)[2] == ':') path->erase(0, 1);
        return std::filesystem::path(std::u8string(path->begin(), path->end()));
#else
        return std::filesystem::path(std::move(*path));
#endif
    } catch (const std::runtime_error&) {
        // libc++ can throw runtime_error directly when widening invalid UTF-8 on Windows.
        return std::nullopt;
    }
}

template <typename T>
struct AsyncResultSlot {
    std::mutex mutex;
    std::optional<T> value;
};

template <typename T>
struct AsyncDelivery {
    std::shared_ptr<AsyncResultSlot<T>> slot{std::make_shared<AsyncResultSlot<T>>()};
    std::function<void(T)> callback;
    trantor::EventLoop* loop{nullptr};
    trantor::TimerId timer{0};
    std::atomic<bool> done{false};

    void deliver(T value) {
        if (done.exchange(true, std::memory_order_acq_rel)) return;
        if (timer != 0 && loop) loop->invalidateTimer(std::exchange(timer, 0));
        if (callback) std::exchange(callback, nullptr)(std::move(value));
    }
};

ResourceResult readLocalFileBytes(
    const std::filesystem::path& path,
    std::size_t maxBytes,
    std::stop_token stop,
    const std::weak_ptr<AsyncResultSlot<ResourceResult>>& wanted) {
#ifndef _WIN32
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) return std::unexpected(std::string("resource file could not be opened"));
    struct FdGuard { int fd; ~FdGuard() { ::close(fd); } } guard{fd};
    struct stat info{};
    if (::fstat(fd, &info) != 0 || !S_ISREG(info.st_mode))
        return std::unexpected(std::string("resource is not a regular file"));
    if (info.st_size < 0 || static_cast<std::uint64_t>(info.st_size) > maxBytes)
        return std::unexpected(sizeLimitError(maxBytes));
    std::vector<std::uint8_t> bytes;
    bytes.reserve(static_cast<std::size_t>(info.st_size));
    std::array<std::uint8_t, 65536> chunk{};
    while (!stop.stop_requested() && !wanted.expired()) {
        const auto count = ::read(fd, chunk.data(), chunk.size());
        if (count == 0) return bytes;
        if (count < 0) {
            if (errno == EINTR) continue;
            return std::unexpected(std::string("resource file could not be read"));
        }
        if (static_cast<std::size_t>(count) > maxBytes - bytes.size())
            return std::unexpected(sizeLimitError(maxBytes));
        bytes.insert(bytes.end(), chunk.begin(), chunk.begin() + count);
    }
    return std::unexpected(std::string("resource read cancelled"));
#else
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec))
        return std::unexpected(std::string("resource is not a regular file"));
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) return std::unexpected(std::string("resource file size is unavailable"));
    if (size > maxBytes) return std::unexpected(sizeLimitError(maxBytes));
    std::ifstream file(path, std::ios::binary);
    if (!file) return std::unexpected(std::string("resource file could not be opened"));
    std::vector<std::uint8_t> bytes;
    bytes.reserve(static_cast<std::size_t>(size));
    std::array<char, 65536> chunk{};
    while (file && !stop.stop_requested() && !wanted.expired()) {
        file.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
        const auto count = static_cast<std::size_t>(file.gcount());
        if (count > maxBytes - bytes.size())
            return std::unexpected(sizeLimitError(maxBytes));
        bytes.insert(bytes.end(), chunk.data(), chunk.data() + count);
    }
    if (stop.stop_requested() || wanted.expired()) return std::unexpected(std::string("resource read cancelled"));
    if (!file.eof()) return std::unexpected(std::string("resource file could not be read"));
    return bytes;
#endif
}

class FileReadPool {
public:
    FileReadPool() {
        for (auto& worker : workers_) worker = std::jthread([this](std::stop_token stop) { run(stop); });
    }

    bool submit(std::function<void(std::stop_token)> task) {
        std::lock_guard lock(mutex_);
        if (tasks_.size() >= 64) return false;
        tasks_.push_back(std::move(task));
        ready_.notify_one();
        return true;
    }

private:
    void run(std::stop_token stop) {
        while (!stop.stop_requested()) {
            std::function<void(std::stop_token)> task;
            {
                std::unique_lock lock(mutex_);
                if (!ready_.wait(lock, stop, [this] { return !tasks_.empty(); })) return;
                task = std::move(tasks_.front());
                tasks_.pop_front();
            }
            if (task) task(stop);
        }
    }

    std::mutex mutex_;
    std::condition_variable_any ready_;
    std::deque<std::function<void(std::stop_token)>> tasks_;
    std::array<std::jthread, 4> workers_;
};

FileReadPool& fileReadPool() {
    static FileReadPool pool;
    return pool;
}

template <typename T, typename Work>
void submitPoolWork(
    trantor::EventLoop* loop,
    double timeoutSeconds,
    const char* timeoutError,
    std::function<void(T)> callback,
    Work work) {
    if (!loop) {
        callback(std::unexpected(std::string("event loop is unavailable")));
        return;
    }
    auto state = std::make_shared<AsyncDelivery<T>>();
    state->callback = std::move(callback);
    state->loop = loop;
    state->timer = loop->runAfter(timeoutSeconds, [state, timeoutError] {
        state->deliver(std::unexpected(std::string(timeoutError)));
    });
    std::weak_ptr<AsyncResultSlot<T>> weakSlot = state->slot;
    std::weak_ptr<AsyncDelivery<T>> weakState = state;
    auto task = [loop, weakSlot, weakState, work = std::move(work)](std::stop_token stop) mutable {
        if (weakSlot.expired()) return;
        auto value = work(stop, weakSlot);
        if (auto slot = weakSlot.lock()) {
            {
                std::lock_guard lock(slot->mutex);
                slot->value.emplace(std::move(value));
            }
            loop->queueInLoop([weakState] {
                auto s = weakState.lock();
                if (!s) return;
                std::optional<T> out;
                {
                    std::lock_guard lock(s->slot->mutex);
                    if (s->slot->value) out.emplace(std::move(*s->slot->value));
                }
                if (out) s->deliver(std::move(*out));
            });
        }
    };
    if (!fileReadPool().submit(std::move(task))) {
        state->deliver(std::unexpected(std::string("resource read queue is full")));
    }
}

} // namespace

std::size_t maxResourceBytes() {
    return parseMaxResourceMiB() * kBytesPerMiB;
}

bool isLocalResourcePathAllowed(std::string_view ref) {
    auto path = localResourcePath(ref);
    if (!path) return false;
    std::error_code ec;
    auto canonical = std::filesystem::weakly_canonical(*path, ec);
    if (ec) canonical = *path;
    if (isSensitiveRuntimeFile(canonical)) return false;
    return checkAllowedLocalDirs(canonical);
}

std::expected<std::optional<std::filesystem::path>, std::string>
resolveLocalResourceFile(std::string_view ref) {
    if (ref.starts_with("base64://") || ref.starts_with("http://") || ref.starts_with("https://")) {
        return std::optional<std::filesystem::path>{std::nullopt};
    }
    auto path = localResourcePath(ref);
    if (!path) {
        return std::unexpected(std::string("invalid resource file path"));
    }
    std::error_code ec;
    auto canonical = std::filesystem::weakly_canonical(*path, ec);
    if (ec) canonical = *path;
    if (isSensitiveRuntimeFile(canonical) || !checkAllowedLocalDirs(canonical)) {
        return std::unexpected(std::string("local resource path is not allowed"));
    }
    if (!std::filesystem::exists(*path, ec)) {
        return std::unexpected(std::string("resource file could not be opened"));
    }
    if (!std::filesystem::is_regular_file(*path, ec)) {
        return std::unexpected(std::string("resource is not a regular file"));
    }
    return std::optional<std::filesystem::path>{std::move(*path)};
}

std::string resourceBaseName(std::string_view ref) {
    std::optional<std::string> decoded;
    if (ref.starts_with(kFileScheme)) {
        decoded = decodeFileUriPath(ref);
        if (!decoded) return {};
        ref = *decoded;
    }
    const auto slash = ref.find_last_of("/\\");
    return std::string(slash == std::string_view::npos ? ref : ref.substr(slash + 1));
}

ResourceResult decodeResourceBase64(std::string_view input) {
    const std::size_t maxBytes = maxResourceBytes();
    std::vector<std::uint8_t> out;
    std::uint32_t bits = 0;
    unsigned bitCount = 0, symbols = 0, padding = 0;
    for (unsigned char c : input) {
        if (c == '\r' || c == '\n') continue;
        if (c == '=') {
            if (++padding > 2) return std::unexpected(std::string("invalid base64 padding"));
            continue;
        }
        const int value = digit(c);
        if (value < 0 || padding) return std::unexpected(std::string("invalid base64 character"));
        ++symbols;
        bits = (bits << 6U) | static_cast<std::uint32_t>(value);
        bitCount += 6;
        if (bitCount >= 8) {
            bitCount -= 8;
            if (out.size() == maxBytes) return std::unexpected(sizeLimitError(maxBytes));
            out.push_back(static_cast<std::uint8_t>((bits >> bitCount) & 0xffU));
        }
    }
    const auto remainder = symbols % 4;
    if (remainder == 1 || (padding && (symbols + padding) % 4 != 0) ||
        (padding && padding != (4 - remainder) % 4) ||
        (bitCount && (bits & ((1U << bitCount) - 1U)) != 0))
        return std::unexpected(std::string("invalid base64 encoding"));
    return out;
}

void loadResource(trantor::EventLoop* loop, const std::string& ref,
                  std::function<void(ResourceResult)> callback,
                  HttpProxy proxy) {
    const std::size_t maxBytes = maxResourceBytes();
    if (ref.rfind("base64://", 0) == 0) {
        auto decoded = decodeResourceBase64(std::string_view(ref).substr(9));
        if (decoded && decoded->empty()) callback(std::unexpected(std::string("base64 resource is empty")));
        else callback(std::move(decoded));
        return;
    }
    if (ref.rfind("http://", 0) == 0 || ref.rfind("https://", 0) == 0) {
        asyncHttp(loop, "GET", ref, {}, {}, maxBytes, [callback = std::move(callback)](auto response) {
            if (!response) callback(std::unexpected(response.error()));
            else if (response->status < 200 || response->status >= 300)
                callback(std::unexpected("resource HTTP status " + std::to_string(response->status)));
            else callback(std::vector<std::uint8_t>(response->body.begin(), response->body.end()));
        }, std::move(proxy));
        return;
    }
    if (!loop) { callback(std::unexpected(std::string("event loop is unavailable"))); return; }
    auto path = localResourcePath(ref);
    if (!path) {
        callback(std::unexpected(std::string("invalid resource file path")));
        return;
    }
    std::error_code ec;
    auto canonical = std::filesystem::weakly_canonical(*path, ec);
    if (ec) canonical = *path;
    if (isSensitiveRuntimeFile(canonical) || !checkAllowedLocalDirs(canonical)) {
        callback(std::unexpected(std::string("local resource path is not allowed")));
        return;
    }
    submitPoolWork<ResourceResult>(
        loop, 30.0, "resource read timed out", std::move(callback),
        [p = std::move(*path), maxBytes](std::stop_token stop, const auto& wanted) {
            return readLocalFileBytes(p, maxBytes, stop, wanted);
        });
}

void hashResourceFile(trantor::EventLoop* loop, std::filesystem::path path,
                      std::function<void(FileHashResult)> callback) {
    submitPoolWork<FileHashResult>(
        loop, 300.0, "resource hash timed out", std::move(callback),
        [p = std::move(path)](std::stop_token, const auto&) {
            return crypto::hashFile(p);
        });
}

} // namespace deepsuki::qqnt::net
