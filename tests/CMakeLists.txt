add_executable(ncolorcode_tests
    test_bands.cpp
    test_colour.cpp
    test_eseries.cpp
    test_value.cpp
    test_version.cpp)
target_link_libraries(ncolorcode_tests PRIVATE
    ncolorcode_core ncolorcode_warnings Catch2::Catch2WithMain)

include(Catch)
catch_discover_tests(ncolorcode_tests)
