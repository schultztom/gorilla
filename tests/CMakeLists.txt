include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
)
# For Windows: Prevent overriding the parent project's compiler/linker settings
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

enable_testing()
include(GoogleTest)

# Bit I/O tests
add_executable(test_bitio test_bitio.cpp)
target_link_libraries(test_bitio GTest::gtest_main)
target_include_directories(test_bitio PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/../include)
gtest_discover_tests(test_bitio)

# Compressor tests
add_executable(test_compressor test_compressor.cpp)
target_link_libraries(test_compressor GTest::gtest_main)
target_include_directories(test_compressor PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/../include)
gtest_discover_tests(test_compressor)

# Decompressor tests
add_executable(test_decompressor test_decompressor.cpp)
target_link_libraries(test_decompressor GTest::gtest_main)
target_include_directories(test_decompressor PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/../include)
gtest_discover_tests(test_decompressor)

# Integration tests
add_executable(test_integration test_integration.cpp)
target_link_libraries(test_integration GTest::gtest_main)
target_include_directories(test_integration PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/../include)
gtest_discover_tests(test_integration)

# TimeSeries tests
add_executable(test_timeseries test_timeseries.cpp)
target_link_libraries(test_timeseries GTest::gtest_main gorilla)
target_include_directories(test_timeseries PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/../include)
gtest_discover_tests(test_timeseries)

# CompressedBlockReader tests
add_executable(test_compressed_block_reader test_compressed_block_reader.cpp)
target_link_libraries(test_compressed_block_reader GTest::gtest_main gorilla)
target_include_directories(test_compressed_block_reader PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/../include)
gtest_discover_tests(test_compressed_block_reader)

# All-in-one test executable
add_executable(run_all_tests 
    run_all_tests.cpp
    test_bitio.cpp
    test_compressor.cpp
    test_decompressor.cpp
    test_integration.cpp
    test_timeseries.cpp
    test_compressed_block_reader.cpp
)
target_link_libraries(run_all_tests GTest::gtest gorilla)
target_include_directories(run_all_tests PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/../include)
gtest_discover_tests(run_all_tests)

# Optional: Keep the old test main for backwards compatibility
ADD_EXECUTABLE(gorilla_tests "")
TARGET_INCLUDE_DIRECTORIES(gorilla_tests PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../include)
TARGET_SOURCES(gorilla_tests PRIVATE testmain.cpp)
TARGET_LINK_LIBRARIES(gorilla_tests GTest::gtest_main)