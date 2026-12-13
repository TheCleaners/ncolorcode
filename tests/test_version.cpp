// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>

#include "core/Version.h"

TEST_CASE("version is a non-empty dotted string", "[core]")
{
    const auto v = ncc::version();
    REQUIRE_FALSE(v.empty());
    CHECK(v.find('.') != std::string_view::npos);
}
