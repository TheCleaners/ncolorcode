// SPDX-License-Identifier: MIT
#include "core/Version.h"

#ifndef NCOLORCODE_VERSION
#  define NCOLORCODE_VERSION "0.0.0-dev"
#endif

namespace ncc {

std::string_view version() noexcept
{
    return NCOLORCODE_VERSION;
}

} // namespace ncc
