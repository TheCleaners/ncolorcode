add_executable(ncolorcode_tests
    test_bands.cpp
    test_cli.cpp
    test_colour.cpp
    test_eseries.cpp
    test_grid.cpp
    test_json.cpp
    test_keys.cpp
    test_manpage.cpp
    test_marking.cpp
    test_term_colour.cpp
    test_tty.cpp
    test_ui_mouse.cpp
    test_ui_state.cpp
    test_ui_view.cpp
    test_value.cpp
    test_version.cpp)
target_compile_definitions(ncolorcode_tests PRIVATE
    NCOLORCODE_MANPAGE="${PROJECT_SOURCE_DIR}/docs/ncolorcode.1"
    NCOLORCODE_DEBIAN_CHANGELOG="${PROJECT_SOURCE_DIR}/debian/changelog"
    NCOLORCODE_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden"
    NCOLORCODE_BINARY="$<TARGET_FILE:ncolorcode>")
target_link_libraries(ncolorcode_tests PRIVATE
    ncolorcode_app ncolorcode_warnings Catch2::Catch2WithMain util)
# The pty test runs the real binary.
add_dependencies(ncolorcode_tests ncolorcode)

include(Catch)
catch_discover_tests(ncolorcode_tests)
