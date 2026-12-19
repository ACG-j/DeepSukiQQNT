module;
#include <cstdint>
#include <memory>

export module deepsuki.qqnt.session.session_epoch;

export namespace deepsuki::qqnt::session::detail {

// Loop-confined. Lifecycle alone advances the epoch. Aliasing keeps the whole
// assembly alive while a completion is running, without owning it from a timer.
class SessionEpoch {
public:
    void bind(const std::shared_ptr<void>& owner) { owner_ = owner; }
    std::uint64_t advance() noexcept { return ++current_; }
    std::uint64_t current() const noexcept { return current_; }

    template <typename T>
    std::weak_ptr<T> weak(T* component) const {
        return std::shared_ptr<T>(owner_.lock(), component);
    }

private:
    std::weak_ptr<void> owner_;
    std::uint64_t current_{0};
};

} // namespace deepsuki::qqnt::session::detail
