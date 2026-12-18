// Compile outside the library to check that its public module is reachable.
import std;
import deepsuki.qqnt;

static_assert(std::string_view{deepsuki::qqnt::kFrameworkVersion}.size() > 0);
