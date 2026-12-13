// SPDX-License-Identifier: MIT
#pragma once

#include <string_view>

namespace ncc {

// The project version, e.g. "0.1.0" (from CMake's project(VERSION)).
[[nodiscard]] std::string_view version() noexcept;

} // namespace ncc
