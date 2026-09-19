#pragma once

#include <cstddef>
#include <random>
#include <string>

namespace tdg {

// Generates a space-separated run of pseudo-random English words with an
// exact total length of `length` characters (the last word is truncated if
// needed to hit the target exactly).
std::string GenerateWordText(std::mt19937_64& rng, size_t length);

} // namespace tdg
