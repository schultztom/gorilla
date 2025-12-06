#include <gtest/gtest.h>
#include <vector>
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

class DecompressorTest : public ::testing::Test {
protected:
    TestBuffer buf;
};

TEST_F(DecompressorTest, DecompressFirstValue) {
    // Compress a single value
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 1000);
    compressor.Compress(1010, 10.0);
    compressor.Finish();
    
    // Decompress
    buf.reset_read();
    bitreader<TestBuffer> bit_reader(buf);
    decompressor<TestBuffer> decomp(bit_reader);
    
    auto first = decomp.decompress_first();
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->time, 1010);
    EXPECT_DOUBLE_EQ(first->value, 10.0);
}

TEST_F(DecompressorTest, DecompressSameValue) {
    // Compress two values that are the same
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 1000);
    compressor.Compress(1010, 10.0);
    compressor.Compress(1020, 10.0);
    compressor.Finish();
    
    // Decompress
    buf.reset_read();
    bitreader<TestBuffer> bit_reader(buf);
    decompressor<TestBuffer> decomp(bit_reader);
    
    auto first = decomp.decompress_first();
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->time, 1010);
    EXPECT_DOUBLE_EQ(first->value, 10.0);
    
    auto second = decomp.decompress_next();
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(second->time, 1020);
    EXPECT_DOUBLE_EQ(second->value, 10.0);
    
    // Should hit end of stream
    auto third = decomp.decompress_next();
    ASSERT_FALSE(third.has_value());
    EXPECT_EQ(third.error().code, BitReaderError::EndOfStream);
}

TEST_F(DecompressorTest, DecompressMultipleValues) {
    // Compress multiple values
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 1622548800);
    compressor.Compress(1622548830, 12.0);
    compressor.Compress(1622548860, 12.5);
    compressor.Compress(1622548890, 13.0);
    compressor.Finish();
    
    // Decompress
    buf.reset_read();
    bitreader<TestBuffer> bit_reader(buf);
    decompressor<TestBuffer> decomp(bit_reader);
    
    auto first = decomp.decompress_first();
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->time, 1622548830);
    EXPECT_DOUBLE_EQ(first->value, 12.0);
    
    auto second = decomp.decompress_next();
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(second->time, 1622548860);
    EXPECT_DOUBLE_EQ(second->value, 12.5);
    
    auto third = decomp.decompress_next();
    ASSERT_TRUE(third.has_value());
    EXPECT_EQ(third->time, 1622548890);
    EXPECT_DOUBLE_EQ(third->value, 13.0);
    
    // Should hit end of stream
    auto fourth = decomp.decompress_next();
    ASSERT_FALSE(fourth.has_value());
    EXPECT_EQ(fourth.error().code, BitReaderError::EndOfStream);
}

TEST_F(DecompressorTest, DecompressXORWithKnownPattern) {
    // Use values that XOR to a simple pattern
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 2000);
    compressor.Compress(2010, 1.0);
    compressor.Compress(2020, 2.0);
    compressor.Finish();
    
    buf.reset_read();
    bitreader<TestBuffer> bit_reader(buf);
    decompressor<TestBuffer> decomp(bit_reader);
    
    auto first = decomp.decompress_first();
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->time, 2010);
    EXPECT_DOUBLE_EQ(first->value, 1.0);
    
    auto second = decomp.decompress_next();
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(second->time, 2020);
    EXPECT_DOUBLE_EQ(second->value, 2.0);
}

TEST_F(DecompressorTest, DecompressConstantTimeDelta) {
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 2000);
    compressor.Compress(2010, 1.0);
    compressor.Compress(2020, 2.0);
    compressor.Compress(2030, 3.0);
    compressor.Finish();
    
    buf.reset_read();
    bitreader<TestBuffer> bit_reader(buf);
    decompressor<TestBuffer> decomp(bit_reader);
    
    auto first = decomp.decompress_first();
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->time, 2010);
    
    auto second = decomp.decompress_next();
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(second->time, 2020);
    
    auto third = decomp.decompress_next();
    ASSERT_TRUE(third.has_value());
    EXPECT_EQ(third->time, 2030);
}

TEST_F(DecompressorTest, DecompressVaryingTimeDeltas) {
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 3000);
    compressor.Compress(3010, 1.0);
    compressor.Compress(3025, 2.0);
    compressor.Compress(3035, 3.0);
    compressor.Finish();
    
    buf.reset_read();
    bitreader<TestBuffer> bit_reader(buf);
    decompressor<TestBuffer> decomp(bit_reader);
    
    auto first = decomp.decompress_first();
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->time, 3010);
    EXPECT_DOUBLE_EQ(first->value, 1.0);
    
    auto second = decomp.decompress_next();
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(second->time, 3025);
    EXPECT_DOUBLE_EQ(second->value, 2.0);
    
    auto third = decomp.decompress_next();
    ASSERT_TRUE(third.has_value());
    EXPECT_EQ(third->time, 3035);
    EXPECT_DOUBLE_EQ(third->value, 3.0);
}

TEST_F(DecompressorTest, DecompressExtensiveTrapezoidPattern) {
    // Compress 1 million values, one second apart, with trapezoid pattern
    // Pattern: ramp up (0-249,999), plateau (250,000-749,999), ramp down (750,000-999,999)
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 5000);
    
    std::vector<std::pair<int32_t, double>> expected_values;
    expected_values.reserve(1000000);
    
    constexpr int NUM_SAMPLES = 1000000;
    constexpr int RAMP_UP_END = NUM_SAMPLES / 4;      // 250,000
    constexpr int PLATEAU_END = 3 * NUM_SAMPLES / 4;  // 750,000
    constexpr double MAX_VALUE = 100.0;
    
    // Generate trapezoid pattern
    for (int i = 0; i < NUM_SAMPLES; ++i) {
        int32_t timestamp = 5000 + i;  // One second apart
        double value;
        
        if (i < RAMP_UP_END) {
            // Ramp up: 0.0 to 100.0
            value = (static_cast<double>(i) / RAMP_UP_END) * MAX_VALUE;
        } else if (i < PLATEAU_END) {
            // Plateau: constant 100.0
            value = MAX_VALUE;
        } else {
            // Ramp down: 100.0 to 0.0
            value = (static_cast<double>(NUM_SAMPLES - 1 - i) / (NUM_SAMPLES - PLATEAU_END)) * MAX_VALUE;
        }
        
        expected_values.push_back({timestamp, value});
        compressor.Compress(timestamp, value);
    }
    compressor.Finish();
    
    // Log compression ratio
    size_t uncompressed_size = NUM_SAMPLES * (sizeof(int32_t) + sizeof(double));
    size_t compressed_size = buf.buffer.size();
    double ratio = static_cast<double>(uncompressed_size) / compressed_size;
    double bits_per_sample = (compressed_size * 8.0) / NUM_SAMPLES;
    
    std::cout << "\nTrapezoid test (1M samples):\n";
    std::cout << "  Uncompressed: " << uncompressed_size << " bytes (" 
              << (uncompressed_size / 1024.0 / 1024.0) << " MB)\n";
    std::cout << "  Compressed: " << compressed_size << " bytes (" 
              << (compressed_size / 1024.0 / 1024.0) << " MB)\n";
    std::cout << "  Compression ratio: " << ratio << "x\n";
    std::cout << "  Space savings: " << (100.0 * (1.0 - 1.0/ratio)) << "%\n";
    std::cout << "  Bits per sample: " << bits_per_sample << " bits\n";
    
    // Decompress and verify (check every 50000th value to keep test fast)
    buf.reset_read();
    bitreader<TestBuffer> bit_reader(buf);
    decompressor<TestBuffer> decomp(bit_reader);
    
    // Verify first value
    auto first = decomp.decompress_first();
    ASSERT_TRUE(first.has_value()) << "Failed to decompress first value";
    EXPECT_EQ(first->time, expected_values[0].first);
    EXPECT_DOUBLE_EQ(first->value, expected_values[0].second);
    
    // Verify remaining values (sample every 50000th to keep test fast)
    size_t check_interval = 2;
    size_t errors = 0;
    for (size_t i = 1; i < expected_values.size(); ++i) {
        auto next = decomp.decompress_next();
        
        if (!next.has_value()) {
            FAIL() << "Failed to decompress value at index " << i 
                   << ": " << next.error().message;
        }
        
        // Only check every Nth value for performance
        if (i % check_interval == 0) {
            if (next->time != expected_values[i].first) {
                errors++;
                if (errors <= 10) {  // Only report first 10 errors
                    std::cerr << "Timestamp mismatch at index " << i 
                              << ": expected " << expected_values[i].first 
                              << ", got " << next->time << "\n";
                }
            }
            if (std::abs(next->value - expected_values[i].second) > 1e-10) {
                errors++;
                if (errors <= 10) {
                    std::cerr << "Value mismatch at index " << i 
                              << ": expected " << expected_values[i].second 
                              << ", got " << next->value << "\n";
                }
            }
        }
    }
    
    EXPECT_EQ(errors, 0) << "Found " << errors << " mismatches during decompression";
    
    // Should hit end of stream
    auto end = decomp.decompress_next();
    ASSERT_FALSE(end.has_value());
    EXPECT_EQ(end.error().code, BitReaderError::EndOfStream);
}

TEST_F(DecompressorTest, DecompressMillionSamplesSinusoidalPattern) {
    // Compress 1 million values, one second apart, with sinusoidal pattern
    // Period: 30 seconds, Amplitude: 10.0, Offset: 50.0
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 10000);
    
    std::vector<std::pair<int32_t, double>> expected_values;
    expected_values.reserve(1000000);
    
    constexpr int NUM_SAMPLES = 1000000;
    constexpr double PERIOD = 30.0;  // seconds
    constexpr double AMPLITUDE = 10.0;
    constexpr double OFFSET = 50.0;
    constexpr double TWO_PI = 6.283185307179586;
    
    // Generate sinusoidal pattern
    for (int i = 0; i < NUM_SAMPLES; ++i) {
        int32_t timestamp = 10000 + i;  // One second apart
        double value = OFFSET + AMPLITUDE * std::sin(TWO_PI * i / PERIOD);
        
        expected_values.push_back({timestamp, value});
        compressor.Compress(timestamp, value);
    }
    compressor.Finish();
    
    // Log compression ratio
    size_t uncompressed_size = NUM_SAMPLES * (sizeof(int32_t) + sizeof(double));  // 12 MB
    size_t compressed_size = buf.buffer.size();
    double ratio = static_cast<double>(uncompressed_size) / compressed_size;
    double bits_per_sample = (compressed_size * 8.0) / NUM_SAMPLES;
    
    std::cout << "\nSinusoidal test (1M samples):\n";
    std::cout << "  Uncompressed: " << uncompressed_size << " bytes (" 
              << (uncompressed_size / 1024.0 / 1024.0) << " MB)\n";
    std::cout << "  Compressed: " << compressed_size << " bytes (" 
              << (compressed_size / 1024.0 / 1024.0) << " MB)\n";
    std::cout << "  Compression ratio: " << ratio << "x\n";
    std::cout << "  Space savings: " << (100.0 * (1.0 - 1.0/ratio)) << "%\n";
    std::cout << "  Bits per sample: " << bits_per_sample << " bits\n";
    
    // Decompress and verify (sample every 10000th value to keep test fast)
    buf.reset_read();
    bitreader<TestBuffer> bit_reader(buf);
    decompressor<TestBuffer> decomp(bit_reader);
    
    // Verify first value
    auto first = decomp.decompress_first();
    ASSERT_TRUE(first.has_value()) << "Failed to decompress first value";
    EXPECT_EQ(first->time, expected_values[0].first);
    EXPECT_DOUBLE_EQ(first->value, expected_values[0].second);
    
    // Verify remaining values (check every 10000th value to avoid test timeout)
    size_t check_interval = 2;
    size_t errors = 0;
    for (size_t i = 1; i < expected_values.size(); ++i) {
        auto next = decomp.decompress_next();
        
        if (!next.has_value()) {
            FAIL() << "Failed to decompress value at index " << i 
                   << ": " << next.error().message;
        }
        
        // Only check every Nth value for performance
        if (i % check_interval == 0) {
            if (next->time != expected_values[i].first) {
                errors++;
                if (errors <= 10) {  // Only report first 10 errors
                    std::cerr << "Timestamp mismatch at index " << i 
                              << ": expected " << expected_values[i].first 
                              << ", got " << next->time << "\n";
                }
            }
            if (std::abs(next->value - expected_values[i].second) > 1e-10) {
                errors++;
                if (errors <= 10) {
                    std::cerr << "Value mismatch at index " << i 
                              << ": expected " << expected_values[i].second 
                              << ", got " << next->value << "\n";
                }
            }
        }
    }
    
    EXPECT_EQ(errors, 0) << "Found " << errors << " mismatches during decompression";
    
    // Should hit end of stream
    auto end = decomp.decompress_next();
    ASSERT_FALSE(end.has_value());
    EXPECT_EQ(end.error().code, BitReaderError::EndOfStream);
}

TEST_F(DecompressorTest, DecompressMillionSamplesConstantValue) {
    // Compress 1 million values, one second apart, with constant value
    // This should achieve near-optimal compression: 1 bit per timestamp + 1 bit per value
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 20000);
    
    std::vector<std::pair<int32_t, double>> expected_values;
    expected_values.reserve(1000000);
    
    constexpr int NUM_SAMPLES = 1000000;
    constexpr double CONSTANT_VALUE = 42.0;
    
    // Generate constant pattern
    for (int i = 0; i < NUM_SAMPLES; ++i) {
        int32_t timestamp = 20000 + i;  // One second apart
        double value = CONSTANT_VALUE;
        
        expected_values.push_back({timestamp, value});
        compressor.Compress(timestamp, value);
    }
    compressor.Finish();
    
    // Log compression ratio
    size_t uncompressed_size = NUM_SAMPLES * (sizeof(int32_t) + sizeof(double));  // 12 MB
    size_t compressed_size = buf.buffer.size();
    double ratio = static_cast<double>(uncompressed_size) / compressed_size;
    double bits_per_sample = (compressed_size * 8.0) / NUM_SAMPLES;
    
    std::cout << "\nConstant value test (1M samples):\n";
    std::cout << "  Uncompressed: " << uncompressed_size << " bytes (" 
              << (uncompressed_size / 1024.0 / 1024.0) << " MB)\n";
    std::cout << "  Compressed: " << compressed_size << " bytes (" 
              << (compressed_size / 1024.0 / 1024.0) << " MB)\n";
    std::cout << "  Compression ratio: " << ratio << "x\n";
    std::cout << "  Space savings: " << (100.0 * (1.0 - 1.0/ratio)) << "%\n";
    std::cout << "  Bits per sample: " << bits_per_sample << " bits\n";
    std::cout << "  (Theoretical minimum: 2 bits = 1 bit timestamp + 1 bit value)\n";
    
    // Decompress and verify (check every 50000th value)
    buf.reset_read();
    bitreader<TestBuffer> bit_reader(buf);
    decompressor<TestBuffer> decomp(bit_reader);
    
    // Verify first value
    auto first = decomp.decompress_first();
    ASSERT_TRUE(first.has_value()) << "Failed to decompress first value";
    EXPECT_EQ(first->time, expected_values[0].first);
    EXPECT_DOUBLE_EQ(first->value, expected_values[0].second);
    
    // Verify remaining values (sample every 50000th to keep test fast)
    size_t check_interval = 2;
    size_t errors = 0;
    for (size_t i = 1; i < expected_values.size(); ++i) {
        auto next = decomp.decompress_next();
        
        if (!next.has_value()) {
            FAIL() << "Failed to decompress value at index " << i 
                   << ": " << next.error().message;
        }
        
        // Only check every Nth value for performance
        if (i % check_interval == 0) {
            if (next->time != expected_values[i].first) {
                errors++;
                if (errors <= 10) {  // Only report first 10 errors
                    std::cerr << "Timestamp mismatch at index " << i 
                              << ": expected " << expected_values[i].first 
                              << ", got " << next->time << "\n";
                }
            }
            if (next->value != expected_values[i].second) {
                errors++;
                if (errors <= 10) {
                    std::cerr << "Value mismatch at index " << i 
                              << ": expected " << expected_values[i].second 
                              << ", got " << next->value << "\n";
                }
            }
        }
    }
    
    EXPECT_EQ(errors, 0) << "Found " << errors << " mismatches during decompression";
    
    // Verify compression efficiency for constant values
    // After first value (32+14+64 = 110 bits), each additional value should be ~2 bits
    // First value: 110 bits
    // Remaining 999,999 values: ~2 bits each = ~2,000,000 bits
    // Plus finish marker: 37 bits
    // Total: ~2,000,147 bits = ~250,019 bytes
    size_t expected_max_size = 250020;  
    EXPECT_EQ(compressed_size, expected_max_size) 
        << "Constant value compression should be highly efficient";
    
    // Should hit end of stream
    auto end = decomp.decompress_next();
    ASSERT_FALSE(end.has_value());
    EXPECT_EQ(end.error().code, BitReaderError::EndOfStream);
}
