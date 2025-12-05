#include <gtest/gtest.h>
#include <vector>
#include "bitwriter.hpp"
#include "compressor.hpp"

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

class CompressorTest : public ::testing::Test {
protected:
    TestBuffer buf;
};

TEST_F(CompressorTest, CompressFirstValue) {
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 1000);
    
    compressor.Compress(1010, 10.0);
    compressor.Finish();
    
    // Breakdown of bits written:
    // - Header: 32 bits
    // - First delta: 14 bits  
    // - First value: 64 bits
    // - Finish marker: 4 + 32 + 1 = 37 bits
    // Total: 32 + 14 + 64 + 37 = 147 bits = 18.375 bytes → 19 bytes (after flush padding)
    EXPECT_EQ(buf.buffer.size(), 19);
}

TEST_F(CompressorTest, CompressSameValue) {
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 1000);
    
    compressor.Compress(1010, 10.0);  // delta=10
    compressor.Compress(1020, 10.0);  // delta=10, dod=0, value unchanged
    compressor.Finish();
    
    // Additional bits for second value:
    // - Timestamp dod=0: 1 bit (just '0')
    // - Value unchanged: 1 bit (just '0')
    // Total: 147 + 1 + 1 = 149 bits = 18.625 bytes → 19 bytes
    EXPECT_EQ(buf.buffer.size(), 19);
}

TEST_F(CompressorTest, CompressMultipleValues) {
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 1622548800);
    
    compressor.Compress(1622548830, 12.0);  // t0+30, v=12.0
    compressor.Compress(1622548860, 12.5);  // t0+60, v=12.5
    compressor.Compress(1622548890, 13.0);  // t0+90, v=13.0
    compressor.Finish();
    
    // Bit-by-bit breakdown:
    // Header: 32 bits
    
    // First value (1622548830, 12.0):
    // - Delta: 30 (14 bits)
    // - Value: 12.0 uncompressed (64 bits)
    // Subtotal: 32 + 14 + 64 = 110 bits
    
    // Second value (1622548860, 12.5):
    // - Timestamp: delta=30, dod=0 → 1 bit ('0')
    // - Value: 12.0 XOR 12.5 = 0x4028000000000000 XOR 0x4029000000000000
    //          = 0x0001000000000000
    //   Leading zeros: 15
    //   Trailing zeros: 48
    //   Meaningful bits: 64-15-48 = 1
    //   First value change: '1' (xor non-zero) + '1' (new block) + 5 bits (leading) + 6 bits (meaningful) + 1 bit (data)
    //   = 1 + 1 + 5 + 6 + 1 = 14 bits
    // Subtotal: 110 + 1 + 14 = 125 bits
    
    // Third value (1622548890, 13.0):
    // - Timestamp: delta=30, dod=0 → 1 bit ('0')
    // - Value: 12.5 XOR 13.0 = 0x4029000000000000 XOR 0x402A000000000000
    //          = 0x0003000000000000
    //   Leading zeros: 14
    //   Trailing zeros: 48
    //   Meaningful bits: 2
    //   New block needed (leading changed from 15 to 14): '1' + '1' + 5 + 6 + 2 = 15 bits
    // Subtotal: 125 + 1 + 15 = 141 bits
    
    // Finish marker: 4 + 32 + 1 = 37 bits
    // Total: 141 + 37 = 178 bits = 22.25 bytes → 23 bytes (after flush padding)
    
    EXPECT_EQ(buf.buffer.size(), 23);
}

TEST_F(CompressorTest, CompressConstantTimeDelta) {
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 2000);
    
    // All with same time delta (10 seconds)
    compressor.Compress(2010, 1.0);
    compressor.Compress(2020, 2.0);
    compressor.Compress(2030, 3.0);
    compressor.Finish();
    
    // Delta-of-delta should be 0 for timestamps (1 bit each after first)
    // Values will vary, so XOR compression applies
    EXPECT_GT(buf.buffer.size(), 19);
}

TEST_F(CompressorTest, CompressVaryingTimeDeltas) {
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 3000);
    
    compressor.Compress(3010, 1.0);  // delta=10
    compressor.Compress(3025, 2.0);  // delta=15, dod=5 → needs 2+7=9 bits
    compressor.Compress(3035, 3.0);  // delta=10, dod=-5 → needs 2+7=9 bits
    compressor.Finish();
    
    EXPECT_GT(buf.buffer.size(), 19);
}

TEST_F(CompressorTest, EmptyStream) {
    BitWriter<TestBuffer> bit_writer(buf);
    Compressor<TestBuffer> compressor(bit_writer, 5000);
    
    // Just write header and finish marker
    compressor.Finish();
    
    // Header: 32 bits
    // Special empty marker: 14 bits (all 1s) + 64 bits (zeros)
    // Finish marker: 37 bits
    // Total: 32 + 14 + 64 + 37 = 147 bits = 19 bytes (after padding)
    EXPECT_EQ(buf.buffer.size(), 19);
}
