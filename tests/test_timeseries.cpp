#include <gtest/gtest.h>
#include "timeseries.h"
#include <thread>
#include <vector>
#include <algorithm>
#include <cmath>

class TimeSeriesTest : public ::testing::Test {
protected:
    void SetUp() override {
        // Base timestamp for tests (2024-01-01 00:00:00 UTC)
        base_time = 1704067200;
    }
    
    int32_t base_time;
};

// Test basic construction
TEST_F(TimeSeriesTest, Construction) {
    timeseries ts("test.metric");
    EXPECT_EQ(ts.key(), "test.metric");
}

// Test case preservation
TEST_F(TimeSeriesTest, CasePreservation) {
    timeseries ts("Test.METRIC.Name");
    EXPECT_EQ(ts.key(), "Test.METRIC.Name");
}

// Test single point append and read
TEST_F(TimeSeriesTest, AppendAndReadSinglePoint) {
    timeseries ts("cpu.usage");
    
    ts.append(base_time, 50.0);
    
    auto results = ts.read_range(base_time, base_time);
    ASSERT_EQ(results.size(), 1);
    EXPECT_EQ(results[0].first, base_time);
    EXPECT_DOUBLE_EQ(results[0].second, 50.0);
}

// Test multiple points within same 2-hour block
TEST_F(TimeSeriesTest, MultiplePointsSameBlock) {
    timeseries ts("memory.used");
    
    // Add 10 points, 1 minute apart, within same 2-hour block
    for (int i = 0; i < 10; ++i) {
        ts.append(base_time + i * 60, 1000.0 + i * 100.0);
    }
    
    auto results = ts.read_range(base_time, base_time + 600);
    ASSERT_EQ(results.size(), 10);
    
    // Verify values
    for (int i = 0; i < 10; ++i) {
        EXPECT_EQ(results[i].first, base_time + i * 60);
        EXPECT_DOUBLE_EQ(results[i].second, 1000.0 + i * 100.0);
    }
}

// Test 2-hour block rotation
TEST_F(TimeSeriesTest, BlockRotation) {
    timeseries ts("disk.io");
    
    // Add points in first 2-hour block
    ts.append(base_time, 100.0);
    ts.append(base_time + 3600, 200.0);  // 1 hour later
    
    // Add points in second 2-hour block (force rotation)
    int32_t next_block = base_time + 2 * 3600;  // 2 hours later
    ts.append(next_block, 300.0);
    ts.append(next_block + 1800, 400.0);  // 30 minutes into second block
    
    // Read all data
    auto results = ts.read_range(base_time, next_block + 3600);
    ASSERT_EQ(results.size(), 4);
    
    EXPECT_EQ(results[0].first, base_time);
    EXPECT_DOUBLE_EQ(results[0].second, 100.0);
    EXPECT_EQ(results[1].first, base_time + 3600);
    EXPECT_DOUBLE_EQ(results[1].second, 200.0);
    EXPECT_EQ(results[2].first, next_block);
    EXPECT_DOUBLE_EQ(results[2].second, 300.0);
    EXPECT_EQ(results[3].first, next_block + 1800);
    EXPECT_DOUBLE_EQ(results[3].second, 400.0);
}

// Test reading specific time range
TEST_F(TimeSeriesTest, ReadTimeRange) {
    timeseries ts("latency.p99");
    
    // Add points every minute for 10 minutes
    for (int i = 0; i < 10; ++i) {
        ts.append(base_time + i * 60, static_cast<double>(i));
    }
    
    // Read only middle 5 points (minutes 3-7)
    auto results = ts.read_range(base_time + 180, base_time + 420);
    ASSERT_EQ(results.size(), 5);
    
    for (size_t i = 0; i < results.size(); ++i) {
        EXPECT_EQ(results[i].first, base_time + (i + 3) * 60);
        EXPECT_DOUBLE_EQ(results[i].second, static_cast<double>(i + 3));
    }
}

// Test empty read range
TEST_F(TimeSeriesTest, EmptyReadRange) {
    timeseries ts("errors.count");
    
    ts.append(base_time, 10.0);
    
    // Query before data exists
    auto results = ts.read_range(base_time - 7200, base_time - 3600);
    EXPECT_EQ(results.size(), 0);
    
    // Query after data exists
    results = ts.read_range(base_time + 7200, base_time + 14400);
    EXPECT_EQ(results.size(), 0);
}

// Test reading from empty time series
TEST_F(TimeSeriesTest, ReadFromEmptyTimeSeries) {
    timeseries ts("empty.metric");
    
    auto results = ts.read_range(base_time, base_time + 3600);
    EXPECT_EQ(results.size(), 0);
}

// Test constant value compression efficiency
TEST_F(TimeSeriesTest, ConstantValues) {
    timeseries ts("constant.metric");
    
    // Add 100 points with same value (should compress very well)
    constexpr int num_points = 100;
    constexpr double constant_value = 42.0;
    
    for (int i = 0; i < num_points; ++i) {
        ts.append(base_time + i, constant_value);
    }
    
    auto results = ts.read_range(base_time, base_time + num_points);
    ASSERT_EQ(results.size(), num_points);
    
    // Verify all values are constant
    for (const auto& point : results) {
        EXPECT_DOUBLE_EQ(point.second, constant_value);
    }
}

// Test varying values
TEST_F(TimeSeriesTest, VaryingValues) {
    timeseries ts("varying.metric");
    
    // Add points with linearly increasing values
    constexpr int num_points = 50;
    
    for (int i = 0; i < num_points; ++i) {
        ts.append(base_time + i * 10, static_cast<double>(i) * 0.5);
    }
    
    auto results = ts.read_range(base_time, base_time + num_points * 10);
    ASSERT_EQ(results.size(), num_points);
    
    // Verify values
    for (int i = 0; i < num_points; ++i) {
        EXPECT_EQ(results[i].first, base_time + i * 10);
        EXPECT_DOUBLE_EQ(results[i].second, static_cast<double>(i) * 0.5);
    }
}

// Test sinusoidal pattern
TEST_F(TimeSeriesTest, SinusoidalPattern) {
    timeseries ts("sine.wave");
    
    constexpr int num_points = 60;
    constexpr double amplitude = 10.0;
    constexpr double offset = 50.0;
    constexpr double period = 30.0;
    constexpr double two_pi = 6.283185307179586;
    
    for (int i = 0; i < num_points; ++i) {
        double value = offset + amplitude * std::sin(two_pi * i / period);
        ts.append(base_time + i, value);
    }
    
    auto results = ts.read_range(base_time, base_time + num_points);
    ASSERT_EQ(results.size(), num_points);
    
    // Verify pattern
    for (int i = 0; i < num_points; ++i) {
        double expected = offset + amplitude * std::sin(two_pi * i / period);
        EXPECT_NEAR(results[i].second, expected, 1e-10);
    }
}

// Test multiple 2-hour blocks
TEST_F(TimeSeriesTest, MultipleBlocks) {
    timeseries ts("multi.block");
    
    // Add data spanning 6 hours (3 blocks of 2 hours each)
    for (int block = 0; block < 3; ++block) {
        int32_t block_start = base_time + block * 2 * 3600;
        // Add 10 points per block
        for (int i = 0; i < 10; ++i) {
            ts.append(block_start + i * 60, static_cast<double>(block * 100 + i));
        }
    }
    
    // Read all data
    auto results = ts.read_range(base_time, base_time + 6 * 3600);
    ASSERT_EQ(results.size(), 30);
    
    // Verify data from each block
    for (int i = 0; i < 30; ++i) {
        int block = i / 10;
        int offset = i % 10;
        EXPECT_EQ(results[i].first, base_time + block * 2 * 3600 + offset * 60);
        EXPECT_DOUBLE_EQ(results[i].second, static_cast<double>(block * 100 + offset));
    }
}

// Test out-of-order timestamps (should still work within same block)
TEST_F(TimeSeriesTest, OutOfOrderTimestamps) {
    timeseries ts("out.of.order");
    
    // Add points out of order within same 2-hour block
    ts.append(base_time + 300, 3.0);
    ts.append(base_time + 100, 1.0);
    ts.append(base_time + 200, 2.0);
    ts.append(base_time + 400, 4.0);
    
    auto results = ts.read_range(base_time, base_time + 500);
    ASSERT_EQ(results.size(), 4);
    
    // Results should be in order they were compressed (not sorted by timestamp)
    EXPECT_EQ(results[0].first, base_time + 300);
    EXPECT_EQ(results[1].first, base_time + 100);
    EXPECT_EQ(results[2].first, base_time + 200);
    EXPECT_EQ(results[3].first, base_time + 400);
}

// Test large dataset (stress test)
TEST_F(TimeSeriesTest, LargeDataset) {
    timeseries ts("large.dataset");
    
    // Add 10,000 points (about 1.4 blocks if 1 second apart)
    constexpr int num_points = 10000;
    
    for (int i = 0; i < num_points; ++i) {
        ts.append(base_time + i, static_cast<double>(i % 100));
    }
    
    auto results = ts.read_range(base_time, base_time + num_points);
    EXPECT_EQ(results.size(), num_points);
}

// Test concurrent writes (basic thread safety)
TEST_F(TimeSeriesTest, ConcurrentWrites) {
    timeseries ts("concurrent.writes");
    
    constexpr int num_threads = 4;
    constexpr int points_per_thread = 100;
    
    std::vector<std::thread> threads;
    
    // Each thread writes to different time ranges to avoid conflicts
    for (int t = 0; t < num_threads; ++t) {
        threads.emplace_back([&ts, t, this]() {
            int32_t thread_base = base_time + t * 10000;
            for (int i = 0; i < points_per_thread; ++i) {
                ts.append(thread_base + i, static_cast<double>(t * 1000 + i));
            }
        });
    }
    
    // Wait for all threads
    for (auto& thread : threads) {
        thread.join();
    }
    
    // Verify all points were written
    auto results = ts.read_range(base_time, base_time + num_threads * 10000 + points_per_thread);
    EXPECT_EQ(results.size(), num_threads * points_per_thread);
}

// Test concurrent reads (thread safety)
TEST_F(TimeSeriesTest, ConcurrentReads) {
    timeseries ts("concurrent.reads");
    
    // Populate with data
    for (int i = 0; i < 1000; ++i) {
        ts.append(base_time + i, static_cast<double>(i));
    }
    
    constexpr int num_threads = 8;
    std::vector<std::thread> threads;
    std::atomic<int> successful_reads{0};
    
    // Multiple threads reading simultaneously
    for (int t = 0; t < num_threads; ++t) {
        threads.emplace_back([&ts, &successful_reads, this]() {
            for (int i = 0; i < 10; ++i) {
                auto results = ts.read_range(base_time, base_time + 1000);
                if (results.size() == 1000) {
                    successful_reads++;
                }
            }
        });
    }
    
    for (auto& thread : threads) {
        thread.join();
    }
    
    EXPECT_EQ(successful_reads, num_threads * 10);
}

// Test block boundary edge case
TEST_F(TimeSeriesTest, BlockBoundaryEdgeCase) {
    timeseries ts("block.boundary");
    
    // Add point at exact 2-hour boundary
    int32_t boundary = (base_time / (2 * 3600)) * (2 * 3600);
    
    ts.append(boundary, 1.0);
    ts.append(boundary + 2 * 3600, 2.0);  // Exactly next block
    ts.append(boundary + 4 * 3600, 3.0);  // Two blocks later
    
    auto results = ts.read_range(boundary, boundary + 4 * 3600);
    ASSERT_EQ(results.size(), 3);
}

// Test read range that spans multiple blocks
TEST_F(TimeSeriesTest, ReadRangeSpanningBlocks) {
    timeseries ts("spanning.blocks");
    
    // Add data in 3 different 2-hour blocks
    ts.append(base_time, 1.0);
    ts.append(base_time + 2 * 3600, 2.0);
    ts.append(base_time + 4 * 3600, 3.0);
    
    // Read range that spans all blocks
    auto results = ts.read_range(base_time, base_time + 5 * 3600);
    ASSERT_EQ(results.size(), 3);
    EXPECT_DOUBLE_EQ(results[0].second, 1.0);
    EXPECT_DOUBLE_EQ(results[1].second, 2.0);
    EXPECT_DOUBLE_EQ(results[2].second, 3.0);
}

// Test reading from closed blocks only (no current block in range)
TEST_F(TimeSeriesTest, ReadFromClosedBlocksOnly) {
    timeseries ts("closed.blocks.only");
    
    // Add data in first block
    ts.append(base_time, 10.0);
    ts.append(base_time + 1800, 20.0);
    ts.append(base_time + 3600, 30.0);
    
    // Add data in second block
    int32_t second_block = base_time + 2 * 3600;
    ts.append(second_block, 40.0);
    ts.append(second_block + 1800, 50.0);
    
    // Add data in third block to close the second block
    int32_t third_block = base_time + 4 * 3600;
    ts.append(third_block, 60.0);
    ts.append(third_block + 1800, 70.0);
    
    // Now read ONLY from the first two closed blocks
    // (third block is current, so query should only touch closed blocks)
    auto results = ts.read_range(base_time, second_block + 3600);
    ASSERT_EQ(results.size(), 5);
    EXPECT_DOUBLE_EQ(results[0].second, 10.0);
    EXPECT_DOUBLE_EQ(results[1].second, 20.0);
    EXPECT_DOUBLE_EQ(results[2].second, 30.0);
    EXPECT_DOUBLE_EQ(results[3].second, 40.0);
    EXPECT_DOUBLE_EQ(results[4].second, 50.0);
}

// Test reading from single closed block
TEST_F(TimeSeriesTest, ReadFromSingleClosedBlock) {
    timeseries ts("single.closed.block");
    
    // Add data in first block with various values
    for (int i = 0; i < 20; ++i) {
        ts.append(base_time + i * 60, static_cast<double>(i * 10));
    }
    
    // Add data in second block to close the first
    int32_t second_block = base_time + 2 * 3600;
    ts.append(second_block, 999.0);
    
    // Read only from the first (now closed) block
    auto results = ts.read_range(base_time, base_time + 2 * 3600 - 1);
    ASSERT_EQ(results.size(), 20);
    
    // Verify all values from closed block
    for (int i = 0; i < 20; ++i) {
        EXPECT_EQ(results[i].first, base_time + i * 60);
        EXPECT_DOUBLE_EQ(results[i].second, static_cast<double>(i * 10));
    }
}

// Test reading from middle closed block
TEST_F(TimeSeriesTest, ReadFromMiddleClosedBlock) {
    timeseries ts("middle.closed.block");
    
    // Create three blocks
    ts.append(base_time, 1.0);
    
    int32_t second_block = base_time + 2 * 3600;
    ts.append(second_block, 2.0);
    ts.append(second_block + 900, 3.0);
    ts.append(second_block + 1800, 4.0);
    
    int32_t third_block = base_time + 4 * 3600;
    ts.append(third_block, 5.0);
    
    // Read only from the middle (second) block which is now closed
    auto results = ts.read_range(second_block, second_block + 2 * 3600 - 1);
    ASSERT_EQ(results.size(), 3);
    EXPECT_DOUBLE_EQ(results[0].second, 2.0);
    EXPECT_DOUBLE_EQ(results[1].second, 3.0);
    EXPECT_DOUBLE_EQ(results[2].second, 4.0);
}

// Test reading multiple closed blocks with no current block in range
TEST_F(TimeSeriesTest, ReadMultipleClosedBlocks) {
    timeseries ts("multiple.closed");
    
    // Create 4 blocks with data
    for (int block = 0; block < 4; ++block) {
        int32_t block_start = base_time + block * 2 * 3600;
        for (int i = 0; i < 5; ++i) {
            ts.append(block_start + i * 300, static_cast<double>(block * 10 + i));
        }
    }
    
    // Add a 5th block to ensure previous blocks are closed
    int32_t fifth_block = base_time + 8 * 3600;
    ts.append(fifth_block, 999.0);
    
    // Read from first 3 closed blocks only (blocks 0, 1, 2)
    auto results = ts.read_range(base_time, base_time + 6 * 3600 - 1);
    ASSERT_EQ(results.size(), 15);  // 5 points per block * 3 blocks
    
    // Verify data integrity
    for (int i = 0; i < 15; ++i) {
        int block = i / 5;
        int offset = i % 5;
        EXPECT_DOUBLE_EQ(results[i].second, static_cast<double>(block * 10 + offset));
    }
}

// Test reading from closed blocks with constant values (compression edge case)
TEST_F(TimeSeriesTest, ReadClosedBlocksConstantValues) {
    timeseries ts("closed.constant");
    
    // Fill first block with constant value
    constexpr double constant = 123.456;
    for (int i = 0; i < 50; ++i) {
        ts.append(base_time + i * 60, constant);
    }
    
    // Create second block to close the first
    int32_t second_block = base_time + 2 * 3600;
    ts.append(second_block, 789.0);
    
    // Read from closed block with constant values
    auto results = ts.read_range(base_time, base_time + 50 * 60);
    ASSERT_EQ(results.size(), 50);
    
    // All values should be exactly the constant
    for (const auto& point : results) {
        EXPECT_DOUBLE_EQ(point.second, constant);
    }
}
