import std;
import deepsuki.qqnt;
import deepsuki.qqnt.util.saturating_u32;
import deepsuki.qqnt.build_probe;

static_assert(__cplusplus > 202302L);
static_assert(deepsuki::qqnt::detail::saturatingU32(0x100000000ULL) == 0xffffffffU);
static_assert(!deepsuki::qqnt::kFrameworkVersion.empty());

int main() {
    // Exercise exception propagation across module units on the target ABI.
    bool caught = false;
    std::jthread worker([&] {
        try {
            checkBounds();
        } catch (const std::out_of_range&) {
            caught = true;
        }
    });
    worker.join();
    if (!caught) return 1;
    std::cout << "probe=" << revision + value() << '\n';
}
