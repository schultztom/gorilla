#include <gtest/gtest.h>
#include "timeseries.h"
#include "bitwriter.hpp"
#include "compressor.hpp"
#include "bitreader.hpp"
#include "decompressor.hpp"
#include <iostream>
#include <iomanip>

// Helper to print buffer contents
void print_buffer(const std::vector<char>& buf, const std::string& label) {
    std::cout << label << " (" << buf.size() << " bytes): ";
    for (size_t i = 0; i < buf.size() && i < 50; ++i) {
        std::cout << std::hex << std::setw(2) << std::setfill('0') 
                  << (static_cast<unsigned char>(buf[i]) & 0xFF) << " ";
    }
    std::cout << std::dec << "\n";
}

TEST(CompressedBlockReaderTest, BitWriterStateTest) {
    // Test BitWriter state after partial writes
    VectorBuffer buffer;
    BitWriter<VectorBuffer> writer(buffer);
    
    // Write 32 bits (header) - should end on byte boundary
    writer.write_bits(0x65920080, 32);
    std::cout << "After 32 bits: buffer size=" << buffer.buffer.size() 
              << ", bits_left=" << (int)writer.get_bits_left() << "\n";
    
    // Write 14 bits (delta) - should have 2 bits left
    writer.write_bits(0x0001, 14);
    std::cout << "After 14 more bits (46 total): buffer size=" << buffer.buffer.size() 
              << ", bits_left=" << (int)writer.get_bits_left() 
              << ", buffer=0x" << std::hex << (int)(unsigned char)writer.get_buffer() << std::dec << "\n";
    
    // Write 64 bits (value) - should have 2 bits left still
    writer.write_bits(0x4049000000000000ULL, 64);
    std::cout << "After 64 more bits (110 total): buffer size=" << buffer.buffer.size() 
              << ", bits_left=" << (int)writer.get_bits_left() 
              << ", buffer=0x" << std::hex << (int)(unsigned char)writer.get_buffer() << std::dec << "\n";
    
    print_buffer(buffer.buffer, "Buffer after 110 bits");
    
    // Expected: 110 bits = 13 full bytes + 6 bits in buffer, so bits_left should be 2
    EXPECT_EQ(buffer.buffer.size(), 13) << "Should have 13 complete bytes";
    EXPECT_EQ(writer.get_bits_left(), 2) << "Should have 2 bits left (6 bits used in partial byte)";
}

TEST(CompressedBlockReaderTest, DirectCompressionTest) {
    // Test direct compression/decompression without timeseries
    VectorBuffer buffer;
    BitWriter<VectorBuffer> writer(buffer);
    Compressor<VectorBuffer> compressor(writer, 1704067200);
    
    // Compress one point
    compressor.Compress(1704067200, 50.0);
    compressor.Finish();
    
    print_buffer(buffer.buffer, "After Finish");
    
    // Decompress
    buffer.reset_read();
    bitreader<VectorBuffer> reader(buffer);
    decompressor<VectorBuffer> decomp(reader);
    
    auto first = decomp.decompress_first();
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->time, 1704067200);
    EXPECT_DOUBLE_EQ(first->value, 50.0);
    
    // Try to read next - should fail
    auto next = decomp.decompress_next();
    EXPECT_FALSE(next.has_value());
}

TEST(CompressedBlockReaderTest, SnapshotWithFinishMarker) {
    // Test creating a snapshot with finish marker manually
    VectorBuffer buffer;
    BitWriter<VectorBuffer> writer(buffer);
    Compressor<VectorBuffer> compressor(writer, 1704067200);
    
    // Compress one point but DON'T call Finish()
    compressor.Compress(1704067200, 50.0);
    
    print_buffer(buffer.buffer, "Before adding finish marker");
    std::cout << "Buffer size: " << buffer.buffer.size() << " bytes = " << (buffer.buffer.size() * 8) << " bits\n";
    std::cout << "Writer bits_left: " << (int)writer.get_bits_left() << "\n";
    std::cout << "Writer buffer: 0x" << std::hex << std::setw(2) << std::setfill('0') << (int)(unsigned char)writer.get_buffer() << std::dec << "\n";
    std::cout << "Bits written: " << ((buffer.buffer.size() * 8) + (8 - writer.get_bits_left())) << "\n";
    std::cout << "Last byte of buffer: 0x" << std::hex << std::setw(2) << std::setfill('0') 
              << (buffer.buffer.empty() ? 0 : (int)(unsigned char)buffer.buffer.back()) << std::dec << "\n";
    
    // Expected: header(32) + first_delta(14) + value(64) = 110 bits
    // 110 bits = 13 bytes + 6 bits, so bits_left should be 2
    std::cout << "Expected bits: 32 (header) + 14 (delta) + 64 (value) = 110 bits\n";
    std::cout << "Expected bytes: 13 full + partial byte with 6 bits used (2 bits left)\n";
    
    // Now manually create a continuation buffer with finish marker
    VectorBuffer continuation_buffer;
    BitWriter<VectorBuffer> continuation_writer(continuation_buffer);
    
    // Copy unflushed bits
    uint8_t bits_left = writer.get_bits_left();
    char partial_byte = writer.get_buffer();
    
    if (bits_left < 8) {
        uint8_t bits_used = 8 - bits_left;
        std::cout << "Copying " << (int)bits_used << " unflushed bits\n";
        for (uint8_t i = 0; i < bits_used; ++i) {
            bool bit = (partial_byte >> (7 - i)) & 1;
            std::cout << "  Bit " << (int)i << ": " << bit << "\n";
            continuation_writer.write_bit(bit);
        }
    }
    
    // Write finish marker
    continuation_writer.write_bits(0x0F, 4);
    continuation_writer.write_bits(0xFFFFFFFF, 32);
    continuation_writer.write_bit(0);
    continuation_writer.flush(0);
    
    print_buffer(continuation_buffer.buffer, "Continuation buffer");
    
    // Concatenate
    VectorBuffer final_buffer;
    final_buffer.buffer = buffer.buffer;
    final_buffer.buffer.insert(
        final_buffer.buffer.end(),
        continuation_buffer.buffer.begin(),
        continuation_buffer.buffer.end()
    );
    
    print_buffer(final_buffer.buffer, "Final concatenated buffer");
    
    // Decompress
    final_buffer.reset_read();
    bitreader<VectorBuffer> reader(final_buffer);
    decompressor<VectorBuffer> decomp(reader);
    
    auto first = decomp.decompress_first();
    ASSERT_TRUE(first.has_value()) << "Failed to read first value";
    EXPECT_EQ(first->time, 1704067200) << "Timestamp mismatch";
    EXPECT_DOUBLE_EQ(first->value, 50.0) << "Value mismatch";
    
    // Try to read next - should fail
    auto next = decomp.decompress_next();
    EXPECT_FALSE(next.has_value()) << "Should not have more values";
}

TEST(CompressedBlockReaderTest, SinglePointReadback) {
    timeseries ts("test.metric");
    int32_t base_time = 1704067200;
    
    // Write single point
    ts.append(base_time, 50.0);
    
    // Read it back
    auto results = ts.read_range(base_time, base_time);
    
    ASSERT_EQ(results.size(), 1) << "Should have exactly 1 result";
    EXPECT_EQ(results[0].first, base_time) << "Timestamp mismatch";
    EXPECT_DOUBLE_EQ(results[0].second, 50.0) << "Value mismatch";
}