cmake_minimum_required(VERSION 3.16)
project(gitdb
    VERSION   0.1.0
    LANGUAGES CXX
)

# ---------------------------------------------------------------
# Global settings
# ---------------------------------------------------------------
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---------------------------------------------------------------
# Options
# ---------------------------------------------------------------
option(GITDB_BUILD_TESTS    "Build unit tests"       ON)
option(GITDB_BUILD_EXAMPLES "Build example programs"  OFF)

# ---------------------------------------------------------------
# Find dependencies
# ---------------------------------------------------------------
# SHA-256 is bundled (include/gitdb/detail/sha256.hpp) — no
# external crypto library required.

# ---------------------------------------------------------------
# Library target
# ---------------------------------------------------------------
add_library(gitdb
    src/types.cpp
    src/node.cpp
    src/btree.cpp
    src/iterator.cpp
    src/commit.cpp
    src/branch.cpp
    src/diff.cpp
    src/merge.cpp
    src/repository.cpp
    src/garbage_collector.cpp
    src/detail/sha256.cpp
    src/storage/disk.cpp
    src/storage/memory.cpp
)

target_include_directories(gitdb
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_compile_options(gitdb PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic>
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
)

# ---------------------------------------------------------------
# Examples
# ---------------------------------------------------------------
if(GITDB_BUILD_EXAMPLES)
    add_executable(gitdb_basic_usage examples/basic_usage.cpp)
    target_link_libraries(gitdb_basic_usage PRIVATE gitdb)
endif()

# ---------------------------------------------------------------
# Core tools
# ---------------------------------------------------------------
add_executable(gitdb_repl
    src/repl/repl.cpp
    src/repl/util.cpp
    src/repl/kv.cpp
    src/repl/commit.cpp
    src/repl/branch.cpp
    src/repl/diff.cpp
    src/repl/merge.cpp
)
target_include_directories(gitdb_repl
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include/gitdb/repl
)
target_link_libraries(gitdb_repl PRIVATE gitdb)

# ---------------------------------------------------------------
# Tests (GoogleTest)
# ---------------------------------------------------------------
if(GITDB_BUILD_TESTS)
    include(FetchContent)
    FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG        v1.14.0
    )
    # Prevent GoogleTest from overriding our compiler/linker options
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)

    enable_testing()

    set(GITDB_TEST_SOURCES
        tests/test_btree.cpp
        tests/test_commit.cpp
        tests/test_branch.cpp
        tests/test_merge.cpp
        tests/test_diff.cpp
        tests/test_types.cpp
        tests/test_node.cpp
        tests/test_repository.cpp
        tests/test_storage.cpp
        tests/test_gc.cpp
    )

    add_executable(gitdb_tests ${GITDB_TEST_SOURCES})
    target_link_libraries(gitdb_tests
        PRIVATE
            gitdb
            GTest::gtest_main
    )

    include(GoogleTest)
    gtest_discover_tests(gitdb_tests)
endif()

# ---------------------------------------------------------------
# Install rules
# ---------------------------------------------------------------
install(TARGETS gitdb
    EXPORT  gitdb-targets
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
)

install(DIRECTORY include/gitdb
    DESTINATION include
)

install(EXPORT gitdb-targets
    FILE        gitdb-config.cmake
    NAMESPACE   gitdb::
    DESTINATION lib/cmake/gitdb
)
