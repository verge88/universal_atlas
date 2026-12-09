#pragma once
#include "atlas/core.hpp"
#include <cstdint>
#include <string_view>
namespace ua {
enum class DeepKind {spiral,elliptical,irregular,cluster,nebula};
const char* deepName(DeepKind kind);
std::uint32_t deepSeed(std::string_view id);
std::vector<Vec> generateDeepPoints(DeepKind kind,std::uint32_t seed,std::size_t count);
}
