// build_info.hpp - version and compiler details of this build.
#pragma once

#include <string>

namespace podclass {

// e.g. "PodClass 0.1.0 (MSVC 19.50.35717, C++20)"
[[nodiscard]] std::string build_summary();

// The C++ standard the compiler reports via __cplusplus, e.g. 202002.
[[nodiscard]] long cxx_standard() noexcept;

}  // namespace podclass
