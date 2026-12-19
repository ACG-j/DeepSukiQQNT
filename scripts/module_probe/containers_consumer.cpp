// Include order matters: this reproduces libstdc++ declaration merging in JSON consumers.
#include <algorithm>
#include <functional>
#include <vector>

import deepsuki.probe.containers;

void useValues() {
    takeValues({});
}
