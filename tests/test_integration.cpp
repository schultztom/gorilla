#include <gtest/gtest.h>
#include <vector>
#include <random>
#include "../src/compressor.hpp"
#include "../src/decompressor.hpp"

struct TestBuffer {
    std::vector<char> buffer;
    size_t read_pos{0};
    
    void write(char c) {
        buffer.push_back(c);
    }
    
    bool read(char &c) {
        if(read_pos >= buffer.size()) {
            return false;
        }
        c = buffer[read_pos++];
        return true;
    }
    
    void reset_read() {
        read_pos = 0;
    }
};

class IntegrationTest : public ::testing::Test {
protected:
    TestBuffer buf;
};

TEST_F(IntegrationTest, RoundtripSingleValue) {
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 1000);
    
    compressor.Compress(1100, 42.5);
    compressor.Finish();
    
    buf.reset_read();
    bitreader<TestBuffer> bit_reader(buf);
    decompressor<TestBuffer> decomp(bit_reader);
    
    auto result = decomp.decompress_first();
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->time, 1100);
    EXPECT_DOUBLE_EQ(result->value, 42.5);
}

TEST_F(IntegrationTest, RoundtripMultipleValues) {
    std::vector<std::pair<int32_t, double>> test_data = {
        {1622548830, 12.0},
        {1622548860, 12.5},
        {1622548890, 13.0},
        {1622548920, 12.8},
        {1622548950, 13.2}
    };
    
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 1622548800);
    
    for (const auto& [time, value] : test_data) {
        compressor.Compress(time, value);
    }
    compressor.Finish();
    
    buf.reset_read();
    bitreader<TestBuffer> bit_reader(buf);
    decompressor<TestBuffer> decomp(bit_reader);
    
    auto first = decomp.decompress_first();
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->time, test_data[0].first);
    EXPECT_DOUBLE_EQ(first->value, test_data[0].second);
    
    for (size_t i = 1; i < test_data.size(); ++i) {
        auto result = decomp.decompress_next();
        ASSERT_TRUE(result.has_value());
        EXPECT_EQ(result->time, test_data[i].first);
        EXPECT_DOUBLE_EQ(result->value, test_data[i].second);
    }
    
    auto end = decomp.decompress_next();
    ASSERT_FALSE(end.has_value());
    EXPECT_EQ(end.error().code, BitReaderError::EndOfStream);
}

TEST_F(IntegrationTest, RoundtripConstantValues) {
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 5000);
    
    // All same value - should compress very efficiently
    for (int i = 0; i < 100; ++i) {
        compressor.Compress(5000 + i * 10, 25.0);
    }
    compressor.Finish();
    
    buf.reset_read();
    bitreader<TestBuffer> bit_reader(buf);
    decompressor<TestBuffer> decomp(bit_reader);
    
    auto first = decomp.decompress_first();
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->time, 5000);
    EXPECT_DOUBLE_EQ(first->value, 25.0);
    
    for (int i = 1; i < 100; ++i) {
        auto result = decomp.decompress_next();
        ASSERT_TRUE(result.has_value());
        EXPECT_EQ(result->time, 5000 + i * 10);
        EXPECT_DOUBLE_EQ(result->value, 25.0);
    }
}

TEST_F(IntegrationTest, RoundtripSlowlyChangingValues) {
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 10000);
    
    // Slowly changing values - good for XOR compression
    double base_value = 100.0;
    for (int i = 0; i < 50; ++i) {
        compressor.Compress(10000 + i * 60, base_value + i * 0.1);
    }
    compressor.Finish();
    
    buf.reset_read();
    bitreader<TestBuffer> bit_reader(buf);
    decompressor<TestBuffer> decomp(bit_reader);
    
    auto first = decomp.decompress_first();
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->time, 10000);
    EXPECT_DOUBLE_EQ(first->value, base_value);
    
    for (int i = 1; i < 50; ++i) {
        auto result = decomp.decompress_next();
        ASSERT_TRUE(result.has_value());
        EXPECT_EQ(result->time, 10000 + i * 60);
        EXPECT_NEAR(result->value, base_value + i * 0.1, 1e-10);
    }
}

TEST_F(IntegrationTest, CompressionRatio) {
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 20000);
    
    // Add 100 data points
    for (int i = 0; i < 100; ++i) {
        compressor.Compress(20000 + i * 30, 50.0 + i * 0.5);
    }
    compressor.Finish();
    
    // Uncompressed size: 100 * (4 bytes timestamp + 8 bytes value) = 1200 bytes
    size_t uncompressed_size = 100 * 12;
    size_t compressed_size = buf.buffer.size();
    
    double ratio = static_cast<double>(uncompressed_size) / compressed_size;
    
    // Expect at least 2:1 compression for this type of data
    EXPECT_GT(ratio, 2.0) << "Compression ratio: " << ratio << ":1";
}

TEST_F(IntegrationTest, EmptyStream) {
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 30000);
    compressor.Finish();
    
    buf.reset_read();
    bitreader<TestBuffer> bit_reader(buf);
    decompressor<TestBuffer> decomp(bit_reader);
    
    auto first = decomp.decompress_first();
    ASSERT_FALSE(first.has_value());
    EXPECT_EQ(first.error().code, BitReaderError::EndOfStream);
}
