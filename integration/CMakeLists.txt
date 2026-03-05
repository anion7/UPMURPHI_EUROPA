cmake_minimum_required(VERSION 3.14)
project(upm_europa_integration VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ----------------------------------------------------------------------------
# Integration library (core logic)
# ----------------------------------------------------------------------------
add_library(upm_europa_lib STATIC
    src/PlanParser.cc
    src/PDDLDomainParser.cc
    src/EuropaPlanDatabase.cc
    src/EuropaPlanBuilder.cc
    src/UPMEuropaIntegration.cc
)

target_include_directories(upm_europa_lib
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

target_compile_options(upm_europa_lib PRIVATE
    -Wall -Wextra -Wpedantic
)

# ----------------------------------------------------------------------------
# Main executable
# ----------------------------------------------------------------------------
add_executable(upm_europa src/main.cc)
target_link_libraries(upm_europa PRIVATE upm_europa_lib)

target_compile_options(upm_europa PRIVATE
    -Wall -Wextra -Wpedantic
)

# ----------------------------------------------------------------------------
# Tests
# ----------------------------------------------------------------------------
enable_testing()

add_executable(test_plan_parser tests/test_plan_parser.cc)
target_link_libraries(test_plan_parser PRIVATE upm_europa_lib)
add_test(NAME PlanParserTest COMMAND test_plan_parser)

add_executable(test_temporal_solver tests/test_temporal_solver.cc)
target_link_libraries(test_temporal_solver PRIVATE upm_europa_lib)
add_test(NAME TemporalSolverTest COMMAND test_temporal_solver)

add_executable(test_integration tests/test_integration.cc)
target_link_libraries(test_integration PRIVATE upm_europa_lib)
add_test(NAME IntegrationTest COMMAND test_integration
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
