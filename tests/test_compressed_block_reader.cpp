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

TEST(CompressedBlockReaderTest, DISABLED_SnapshotWithFinishMarker) {
    // Test creating a snapshot with finish marker manually
    VectorBuffer buffer;
    BitWriter<VectorBuffer> writer(buffer);
    Compressor<VectorBuffer> compressor(writer, 1704067200);
    
    std::cout << "Before Compress: buffer size=" << buffer.buffer.size() 
              << ", bits_left=" << (int)writer.get_bits_left() << "\n";
    
    // Compress one point but DON'T call Finish()
    compressor.Compress(1704067200, 50.0);
    
    std::cout << "After Compress: buffer size=" << buffer.buffer.size() 
              << ", bits_left=" << (int)writer.get_bits_left() << "\n";
    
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

TEST(CompressedBlockReaderTest, BitWriterFlushBehavior) {
    // Test to understand when BitWriter flushes its internal buffer
    VectorBuffer buffer;
    BitWriter<VectorBuffer> writer(buffer);
    
    std::cout << "\n=== BitWriter Flush Behavior Test ===\n";
    std::cout << "Initial: buffer size=" << buffer.buffer.size() 
              << ", bits_left=" << (int)writer.get_bits_left() << "\n";
    
    // Write exactly 6 bits
    writer.write_bits(0b101010, 6);
    std::cout << "After 6 bits: buffer size=" << buffer.buffer.size() 
              << ", bits_left=" << (int)writer.get_bits_left()
              << ", buffer=0x" << std::hex << (int)(unsigned char)writer.get_buffer() << std::dec << "\n";
    
    // Verify: 6 bits used, 2 bits left, nothing flushed yet
    EXPECT_EQ(buffer.buffer.size(), 0) << "No bytes should be flushed yet";
    EXPECT_EQ(writer.get_bits_left(), 2) << "Should have 2 bits left";
    
    // Now write 2 more bits to complete the byte
    writer.write_bits(0b11, 2);
    std::cout << "After 2 more bits (8 total): buffer size=" << buffer.buffer.size() 
              << ", bits_left=" << (int)writer.get_bits_left()
              << ", buffer=0x" << std::hex << (int)(unsigned char)writer.get_buffer() << std::dec << "\n";
    
    // Verify: byte should be flushed
    EXPECT_EQ(buffer.buffer.size(), 1) << "One byte should be flushed";
    EXPECT_EQ(writer.get_bits_left(), 8) << "Buffer should be empty (8 bits left)";
    
    // Check the flushed byte: 101010 11 = 0xAB
    EXPECT_EQ((unsigned char)buffer.buffer[0], 0xAB) << "Flushed byte should be 0xAB";
}

TEST(CompressedBlockReaderTest, CompressorBitCount) {
    // Test to verify exactly how many bits Compressor writes
    VectorBuffer buffer;
    BitWriter<VectorBuffer> writer(buffer);
    
    std::cout << "\n=== Compressor Bit Count Test ===\n";
    
    // Create compressor with header
    Compressor<VectorBuffer> compressor(writer, 1704067200);
    std::cout << "After header: buffer size=" << buffer.buffer.size() 
              << ", bits_left=" << (int)writer.get_bits_left() << "\n";
    print_buffer(buffer.buffer, "After header");
    
    // Header should be 32 bits = 4 bytes
    EXPECT_EQ(buffer.buffer.size(), 4) << "Header should be 4 bytes";
    EXPECT_EQ(writer.get_bits_left(), 8) << "Buffer should be empty after header";
    
    // Now compress one point
    std::cout << "Value 50.0 as uint64: 0x" << std::hex;
    union { double d; uint64_t u; } conv;
    conv.d = 50.0;
    std::cout << conv.u << std::dec << "\n";
    
    compressor.Compress(1704067200, 50.0);
    std::cout << "After Compress: buffer size=" << buffer.buffer.size() 
              << ", bits_left=" << (int)writer.get_bits_left()
              << ", buffer=0x" << std::hex << (int)(unsigned char)writer.get_buffer() << std::dec << "\n";
    print_buffer(buffer.buffer, "After first point");
    
    // Calculate actual bits written
    size_t total_bits = buffer.buffer.size() * 8;
    if (writer.get_bits_left() < 8) {
        total_bits += (8 - writer.get_bits_left());
    }
    std::cout << "Total bits written: " << total_bits << "\n";
    std::cout << "Expected: 32 (header) + 14 (delta) + 64 (value) = 110 bits\n";
    
    // Expected: 32 + 14 + 64 = 110 bits
    // 110 bits = 13 bytes + 6 bits
    EXPECT_EQ(buffer.buffer.size(), 13) << "Should have 13 complete bytes";
    EXPECT_EQ(writer.get_bits_left(), 2) << "Should have 2 bits left (6 bits used in partial byte)";
}

TEST(CompressedBlockReaderTest, ManualFinishMarkerConstruction) {
    // Test manually constructing the finish marker at the correct bit position
    VectorBuffer buffer;
    BitWriter<VectorBuffer> writer(buffer);
    
    std::cout << "\n=== Manual Finish Marker Construction Test ===\n";
    
    // Write 6 bits to simulate partial byte state
    writer.write_bits(0b000000, 6);  // Last 6 bits of value (all zeros for 50.0)
    std::cout << "After 6 bits: buffer size=" << buffer.buffer.size() 
              << ", bits_left=" << (int)writer.get_bits_left() << "\n";
    
    EXPECT_EQ(buffer.buffer.size(), 0) << "No bytes flushed yet";
    EXPECT_EQ(writer.get_bits_left(), 2) << "2 bits left in internal buffer";
    
    // Now write finish marker (should complete the partial byte and continue)
    writer.write_bits(0x0F, 4);  // First 4 bits of finish marker
    std::cout << "After 4 more bits (10 total): buffer size=" << buffer.buffer.size() 
              << ", bits_left=" << (int)writer.get_bits_left() << "\n";
    
    // 6 + 4 = 10 bits, so we should have 1 byte flushed, 2 bits in buffer
    EXPECT_EQ(buffer.buffer.size(), 1) << "Should have 1 byte flushed";
    EXPECT_EQ(writer.get_bits_left(), 6) << "Should have 6 bits left";
    
    // Check the flushed byte: 000000 11 = 0x03
    std::cout << "Flushed byte: 0x" << std::hex << (int)(unsigned char)buffer.buffer[0] << std::dec << "\n";
    EXPECT_EQ((unsigned char)buffer.buffer[0], 0x03) << "First byte should be 0x03";
    
    // Continue writing the rest of the finish marker
    writer.write_bits(0xFFFFFFFF, 32);
    writer.write_bit(0);
    writer.flush(0);
    
    print_buffer(buffer.buffer, "Complete finish marker from partial byte");
    
    // Expected: 000000 1111 11111111 11111111 11111111 11111111 0 (padding)
    // = 0x03 FF FF FF FF F0
    EXPECT_EQ(buffer.buffer.size(), 6) << "Should have 6 bytes total";
}

TEST(CompressedBlockReaderTest, DirectBitWriterTest) {
    // Test writing the same bits directly with BitWriter to see expected output
    VectorBuffer buffer;
    BitWriter<VectorBuffer> writer(buffer);
    
    std::cout << "\n=== Direct BitWriter Test ===\n";
    
    // Write header (32 bits)
    writer.write_bits(0x65920080, 32);
    print_buffer(buffer.buffer, "After header");
    
    // Write delta (14 bits, value=0)
    writer.write_bits(0, 14);
    std::cout << "After 14-bit delta: buffer size=" << buffer.buffer.size() 
              << ", bits_left=" << (int)writer.get_bits_left() << "\n";
    print_buffer(buffer.buffer, "After delta");
    
    // Write value (64 bits, 50.0 = 0x4049000000000000)
    writer.write_bits(0x4049000000000000ULL, 64);
    std::cout << "After 64-bit value: buffer size=" << buffer.buffer.size() 
              << ", bits_left=" << (int)writer.get_bits_left()
              << ", buffer=0x" << std::hex << (int)(unsigned char)writer.get_buffer() << std::dec << "\n";
    print_buffer(buffer.buffer, "After value");
    
    // Verify
    size_t total_bits = buffer.buffer.size() * 8;
    if (writer.get_bits_left() < 8) {
        total_bits += (8 - writer.get_bits_left());
    }
    std::cout << "Total bits: " << total_bits << "\n";
    std::cout << "Bits in internal buffer: " << (8 - writer.get_bits_left()) << "\n";
    
    EXPECT_EQ(total_bits, 110) << "Should have 110 bits";
    EXPECT_EQ(buffer.buffer.size(), 13) << "Should have 13 complete bytes";
    EXPECT_EQ(writer.get_bits_left(), 2) << "Should have 2 bits left";
}

TEST(CompressedBlockReaderTest, ExtractPartialByteTest) {
    // Test extracting bits from the last byte when it's partial
    VectorBuffer buffer;
    BitWriter<VectorBuffer> writer(buffer);
    
    std::cout << "\n=== Extract Partial Byte Test ===\n";
    
    // Simulate the state after compressing 110 bits
    // Write 104 bits (13 complete bytes)
    for (int i = 0; i < 13; ++i) {
        writer.write_bits(0x00, 8);
    }
    
    // Now write 6 more bits
    writer.write_bits(0b000000, 6);
    
    std::cout << "After 110 bits: buffer size=" << buffer.buffer.size() 
              << ", bits_left=" << (int)writer.get_bits_left()
              << ", buffer=0x" << std::hex << (int)(unsigned char)writer.get_buffer() << std::dec << "\n";
    
    // Calculate total bits
    size_t total_bits_written = buffer.buffer.size() * 8;
    uint8_t bits_left = writer.get_bits_left();
    if (bits_left < 8) {
        total_bits_written += (8 - bits_left);
    }
    std::cout << "Total bits written: " << total_bits_written << "\n";
    
    // Determine how many bits are in the internal buffer
    uint8_t bits_in_buffer = (bits_left < 8) ? (8 - bits_left) : 0;
    std::cout << "Bits in internal buffer: " << (int)bits_in_buffer << "\n";
    
    EXPECT_EQ(total_bits_written, 110) << "Should have 110 bits total";
    EXPECT_EQ(buffer.buffer.size(), 13) << "Should have 13 complete bytes";
    EXPECT_EQ(bits_in_buffer, 6) << "Should have 6 bits in internal buffer";
    
    // Extract those 6 bits
    char partial_byte = writer.get_buffer();
    std::cout << "Partial byte value: 0x" << std::hex << (int)(unsigned char)partial_byte << std::dec << "\n";
    
    // The 6 bits are in the upper 6 bits of the byte (MSB first)
    // 000000xx -> should be 0x00 (upper 6 bits)
    EXPECT_EQ((unsigned char)partial_byte & 0xFC, 0x00) << "Upper 6 bits should be 0";
}

TEST(CompressedBlockReaderTest, DISABLED_SinglePointReadback) {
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