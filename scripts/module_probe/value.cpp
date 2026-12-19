module deepsuki.qqnt.build_probe;
import std;

int value() { return 10; }

void checkBounds() {
    (void)std::span<const int>{}.at(0);
}
