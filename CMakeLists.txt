cmake_minimum_required(VERSION 3.25)
project(ncolorcode
    VERSION 0.1.0
    DESCRIPTION "Terminal decoder for electronic component colour bands and markings"
    HOMEPAGE_URL "https://github.com/TheCleaners/ncolorcode"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(GNUInstallDirs)

# --- options ------------------------------------------------------------------
option(NCOLORCODE_BUILD_TESTS   "Build the unit tests (needs Catch2 v3)" ${PROJECT_IS_TOP_LEVEL})
option(NCOLORCODE_INSTALL_ALIAS "Install the short 'nco' alias next to ncolorcode" ON)
option(NCOLORCODE_WERROR        "Treat compiler warnings as errors" OFF)
option(NCOLORCODE_CLANG_TIDY    "Run clang-tidy inline during the build" OFF)
set(NCOLORCODE_SANITIZE "" CACHE STRING
    "Comma-separated -fsanitize= list for every target, e.g. 'address,undefined'")

# --- sanitizers (global, so tests and all libraries are instrumented alike) ----
if(NCOLORCODE_SANITIZE)
    add_compile_options(-fsanitize=${NCOLORCODE_SANITIZE} -fno-omit-frame-pointer
                        -fno-sanitize-recover=all)
    add_link_options(-fsanitize=${NCOLORCODE_SANITIZE})
    message(STATUS "ncolorcode: sanitizers enabled: ${NCOLORCODE_SANITIZE}")
endif()

# --- clang-tidy ---------------------------------------------------------------
if(NCOLORCODE_CLANG_TIDY)
    find_program(NCOLORCODE_CLANG_TIDY_EXE NAMES clang-tidy REQUIRED)
    set(CMAKE_CXX_CLANG_TIDY "${NCOLORCODE_CLANG_TIDY_EXE}")
endif()

# --- warnings (applied to our own targets only, never to third-party code) ----
add_library(ncolorcode_warnings INTERFACE)
target_compile_options(ncolorcode_warnings INTERFACE
    -Wall -Wextra -Wpedantic
    -Wconversion -Wsign-conversion -Wshadow -Wold-style-cast -Wcast-align
    -Wnon-virtual-dtor -Woverloaded-virtual -Wnull-dereference
    -Wdouble-promotion -Wformat=2 -Wimplicit-fallthrough
    $<$<BOOL:${NCOLORCODE_WERROR}>:-Werror>)

# --- core: pure decoding logic, no terminal I/O ---------------------------------
add_library(ncolorcode_core STATIC
    src/core/Bands.cpp
    src/core/Colour.cpp
    src/core/ESeries.cpp
    src/core/Marking.cpp
    src/core/Value.cpp
    src/core/Version.cpp)
target_include_directories(ncolorcode_core PUBLIC src)
target_compile_definitions(ncolorcode_core PRIVATE
    NCOLORCODE_VERSION="${PROJECT_VERSION}")
target_link_libraries(ncolorcode_core PRIVATE ncolorcode_warnings)

# --- app: terminal styling, palette and the CLI (pure: strings in, strings out)
add_library(ncolorcode_app STATIC
    src/cli/Cli.cpp
    src/cli/Json.cpp
    src/term/Colour.cpp
    src/term/Grid.cpp
    src/term/Keys.cpp
    src/term/Terminal.cpp
    src/ui/App.cpp
    src/ui/Results.cpp
    src/ui/State.cpp
    src/ui/View.cpp)
target_link_libraries(ncolorcode_app
    PUBLIC ncolorcode_core
    PRIVATE ncolorcode_warnings)

# --- the program: process environment + I/O only ---------------------------------
add_executable(ncolorcode src/cli/main.cpp)
target_link_libraries(ncolorcode PRIVATE ncolorcode_app ncolorcode_warnings)
install(TARGETS ncolorcode RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
# No nco.1 link: Debian's netCDF "nco" package owns man1/nco.1. The page's
# NAME line lists nco, so man-db still finds it as "man nco".
install(FILES docs/ncolorcode.1 DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)

if(NCOLORCODE_INSTALL_ALIAS)
    # Short alias. A relative symlink, so it survives DESTDIR staging and relocation.
    add_custom_command(TARGET ncolorcode POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E create_symlink ncolorcode
                "$<TARGET_FILE_DIR:ncolorcode>/nco"
        VERBATIM)
    # The prefix is resolved at install time so `cmake --install --prefix` works.
    install(CODE "
        set(_nco \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}/nco\")
        message(STATUS \"Installing: \${_nco} -> ncolorcode\")
        file(CREATE_LINK ncolorcode \"\${_nco}\" SYMBOLIC)
    ")
endif()

# --- tests ----------------------------------------------------------------------
if(NCOLORCODE_BUILD_TESTS)
    find_package(Catch2 3 QUIET)
    if(Catch2_FOUND)
        enable_testing()
        add_subdirectory(tests)
    else()
        message(WARNING "ncolorcode: Catch2 v3 not found; tests will not be built "
                        "(install catch2 / catch2-devel, or pass -DNCOLORCODE_BUILD_TESTS=OFF)")
    endif()
endif()
