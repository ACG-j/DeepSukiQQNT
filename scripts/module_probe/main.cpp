import std;
import deepsuki.qqnt;
import deepsuki.qqnt.build_probe;
#ifdef _MSVC_LANG
static_assert(_MSVC_LANG > 202302L);
#else
static_assert(__cplusplus > 202302L);
#endif

static_assert(!deepsuki::qqnt::kFrameworkVersion.empty());

int main() {
    std::println("probe={}", revision + value());
}
