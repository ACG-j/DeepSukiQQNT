#pragma once

// Load these declarations before JSON so GCC can merge their noexcept
// specifications with those in named modules (native Windows Arm GCC 17).
#include <functional>
#include <vector>
#include <nlohmann/json.hpp>
