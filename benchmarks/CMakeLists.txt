# Old legacy supported
cmake_minimum_required(VERSION 3.31 FATAL_ERROR)

include(FetchContent)

FetchContent_Declare(
  counters
  GIT_REPOSITORY https://github.com/HedgehogInTheCPP/counters.git
  GIT_TAG v4.2.0
)

FetchContent_MakeAvailable(counters)

add_executable(realbenchmark benchmark.cpp benchmark_hints.cpp)
target_link_libraries(realbenchmark PRIVATE counters::counters)
add_executable(bench_ip bench_ip.cpp)
add_executable(bench_uint16 bench_uint16.cpp)
add_executable(bench_int bench_int.cpp)
add_executable(bench_hex bench_hex.cpp)
target_link_libraries(bench_ip PRIVATE counters::counters)
target_link_libraries(bench_uint16 PRIVATE counters::counters)
target_link_libraries(bench_int PRIVATE counters::counters)
target_link_libraries(bench_hex PRIVATE counters::counters)

set_property(
    TARGET realbenchmark
    PROPERTY CXX_STANDARD 23)
set_property(
    TARGET bench_ip
    PROPERTY CXX_STANDARD 23)
set_property(
    TARGET bench_uint16
    PROPERTY CXX_STANDARD 23)
set_property(
    TARGET bench_int
    PROPERTY CXX_STANDARD 23)
set_property(
    TARGET bench_hex
    PROPERTY CXX_STANDARD 23)
target_link_libraries(realbenchmark PUBLIC fast_float)
target_link_libraries(bench_ip PUBLIC fast_float)
target_link_libraries(bench_uint16 PUBLIC fast_float)
target_link_libraries(bench_int PUBLIC fast_float)
target_link_libraries(bench_hex PUBLIC fast_float)

include(ExternalProject)

# Define the external project
ExternalProject_Add(simple_fastfloat_benchmark
    GIT_REPOSITORY https://github.com/lemire/simple_fastfloat_benchmark.git
    GIT_TAG        master  # or specify a particular commit/tag/branch
    SOURCE_DIR     ${CMAKE_BINARY_DIR}/simple_fastfloat_benchmark
    BINARY_DIR     ${CMAKE_BINARY_DIR}/simple_fastfloat_benchmark-build
    CONFIGURE_COMMAND ""
    BUILD_COMMAND ""
    INSTALL_COMMAND ""
)
set(DATA_DIR ${CMAKE_BINARY_DIR}/simple_fastfloat_benchmark/data)

add_custom_target(CopyData ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${DATA_DIR} ${CMAKE_CURRENT_BINARY_DIR}/data
    DEPENDS simple_fastfloat_benchmark
)
add_dependencies(realbenchmark CopyData)
add_dependencies(bench_hex CopyData)
target_compile_definitions(realbenchmark PUBLIC BENCHMARK_DATA_DIR="${CMAKE_CURRENT_BINARY_DIR}/data")
target_compile_definitions(bench_hex PUBLIC BENCHMARK_DATA_DIR="${CMAKE_CURRENT_BINARY_DIR}/data")
