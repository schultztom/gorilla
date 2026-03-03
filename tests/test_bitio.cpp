#include <gtest/gtest.h>
#include <bitset>
#include <vector>
#include "../src/bitwriter.hpp"
#include "../src/bitreader.hpp"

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

class BitWriterTest : public ::testing::Test {
protected:
    TestBuffer buf;
};

class BitReaderTest : public ::testing::Test {
protected:
    TestBuffer buf;
};

class BitIOTest : public ::testing::Test {
protected:
    TestBuffer buf;
};

TEST_F(BitWriterTest, WriteSingleBits) {
    BitWriter<TestBuffer> writer(buf);
    
    // Write 8 individual bits: 10101010
    writer.write_bit(1);
    writer.write_bit(0);
    writer.write_bit(1);
    writer.write_bit(0);
    writer.write_bit(1);
    writer.write_bit(0);
    writer.write_bit(1);
    writer.write_bit(0);
    writer.flush(0);
    
    ASSERT_EQ(buf.buffer.size(), 1);
    EXPECT_EQ(static_cast<uint8_t>(buf.buffer[0]), 0xAA);
}

TEST_F(BitWriterTest, WritePartialByte) {
    BitWriter<TestBuffer> writer(buf);
    
    // Write 5 bits: 10101
    writer.write_bit(1);
    writer.write_bit(0);
    writer.write_bit(1);
    writer.write_bit(0);
    writer.write_bit(1);
    writer.flush(0);
    
    ASSERT_EQ(buf.buffer.size(), 1);
    EXPECT_EQ(static_cast<uint8_t>(buf.buffer[0]), 0xA8);
}

TEST_F(BitWriterTest, WriteBitsFunction) {
    BitWriter<TestBuffer> writer(buf);
    
    // Write 14 bits: value 10 = 00000000001010
    writer.write_bits(10, 14);
    writer.flush(0);
    
    ASSERT_EQ(buf.buffer.size(), 2);
    EXPECT_EQ(static_cast<uint8_t>(buf.buffer[0]), 0x00);
    EXPECT_EQ(static_cast<uint8_t>(buf.buffer[1]), 0x28);
}

TEST_F(BitWriterTest, WriteMixedBitsAndBytes) {
    BitWriter<TestBuffer> writer(buf);
    
    // Write 3 bits: 101
    writer.write_bit(1);
    writer.write_bit(0);
    writer.write_bit(1);
    // Write 8 bits: 11001100
    writer.write_bits(0xCC, 8);
    // Write 5 bits: 11111
    writer.write_bits(0x1F, 5);
    writer.flush(0);
    
    // Total: 3+8+5 = 16 bits = 2 bytes exactly
    ASSERT_EQ(buf.buffer.size(), 2);
    EXPECT_EQ(static_cast<uint8_t>(buf.buffer[0]), 0xB9);
    EXPECT_EQ(static_cast<uint8_t>(buf.buffer[1]), 0x9F);
}

TEST_F(BitReaderTest, ReadSingleBits) {
    buf.buffer = {static_cast<char>(0xAA)};  // 10101010
    bitreader<TestBuffer> reader(buf);
    
    EXPECT_TRUE(reader.read_bit().value());
    EXPECT_FALSE(reader.read_bit().value());
    EXPECT_TRUE(reader.read_bit().value());
    EXPECT_FALSE(reader.read_bit().value());
    EXPECT_TRUE(reader.read_bit().value());
    EXPECT_FALSE(reader.read_bit().value());
    EXPECT_TRUE(reader.read_bit().value());
    EXPECT_FALSE(reader.read_bit().value());
}

TEST_F(BitReaderTest, ReadBitsAligned) {
    buf.buffer = {static_cast<char>(0xFF)};
    bitreader<TestBuffer> reader(buf);
    
    auto value = reader.read_bits(8);
    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(value.value(), 0xFF);
}

TEST_F(BitReaderTest, ReadBitsUnaligned) {
    buf.buffer = {0x00, 0x28};  // 00000000 00101000
    bitreader<TestBuffer> reader(buf);
    
    auto value = reader.read_bits(14);
    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(value.value(), 10);
}

TEST_F(BitReaderTest, ReadPartialThenByte) {
    buf.buffer = {0x00, 0x28, static_cast<char>(0xFF)};
    bitreader<TestBuffer> reader(buf);
    
    // Read 14 bits (value 10)
    auto value1 = reader.read_bits(14);
    ASSERT_TRUE(value1.has_value());
    EXPECT_EQ(value1.value(), 10);
    
    // Read byte spanning boundaries
    auto byte1 = reader.read_byte();
    ASSERT_TRUE(byte1.has_value());
    EXPECT_EQ(byte1.value(), 0x3F);
}

TEST_F(BitIOTest, Read64BitValueUnaligned) {
    // Write 14 bits (value 10), then 64 bits (value 1.0 = 0x3FF0000000000000)
    BitWriter<TestBuffer> writer(buf);
    writer.write_bits(10, 14);
    writer.write_bits(0x3FF0000000000000ULL, 64);
    writer.flush(0);
    
    buf.reset_read();
    
    bitreader<TestBuffer> reader(buf);
    auto delta = reader.read_bits(14);
    ASSERT_TRUE(delta.has_value());
    EXPECT_EQ(delta.value(), 10);
    
    auto value = reader.read_bits(64);
    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(value.value(), 0x3FF0000000000000ULL);
    
    // Convert to double
    union {
        uint64_t u;
        double d;
    } converter;
    converter.u = value.value();
    EXPECT_DOUBLE_EQ(converter.d, 1.0);
}

TEST_F(BitIOTest, RoundtripVariousValues) {
    struct TestCase {
        uint64_t value;
        size_t bits;
    };
    
    TestCase cases[] = {
        {0, 1},
        {1, 1},
        {0x0F, 4},
        {0xFF, 8},
        {0x1234, 16},
        {0x12345678, 32},
        {0x123456789ABCDEF0ULL, 64},
    };
    
    for (const auto& tc : cases) {
        TestBuffer testbuf;
        BitWriter<TestBuffer> writer(testbuf);
        writer.write_bits(tc.value, tc.bits);
        writer.flush(0);
        
        testbuf.reset_read();
        bitreader<TestBuffer> reader(testbuf);
        auto result = reader.read_bits(tc.bits);
        
        ASSERT_TRUE(result.has_value());
        EXPECT_EQ(result.value(), tc.value);
    }
}

TEST_F(BitIOTest, WriteReadSequence) {
    BitWriter<TestBuffer> writer(buf);
    
    // Simulate writing timestamp and value like in compressor
    writer.write_bits(0x60B62140, 32);  // header
    writer.write_bits(30, 14);           // delta
    writer.write_bits(0x4028000000000000ULL, 64);  // value 12.0
    writer.flush(0);
    
    buf.reset_read();
    
    bitreader<TestBuffer> reader(buf);
    auto header = reader.read_bits(32);
    auto delta = reader.read_bits(14);
    auto value = reader.read_bits(64);
    
    ASSERT_TRUE(header.has_value());
    EXPECT_EQ(header.value(), 0x60B62140);
    
    ASSERT_TRUE(delta.has_value());
    EXPECT_EQ(delta.value(), 30);
    
    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(value.value(), 0x4028000000000000ULL);
    
    union {
        uint64_t u;
        double d;
    } converter;
    converter.u = value.value();
    EXPECT_DOUBLE_EQ(converter.d, 12.0);
}

// Add these tests to the existing test_bitio.cpp file

// Test error handling when reading beyond available data
TEST_F(BitReaderTest, ReadBitEndOfStream) {
    buf.buffer = {static_cast<char>(0xAA)};  // 1 byte = 8 bits
    bitreader<TestBuffer> reader(buf);
    
    // Read all 8 bits successfully
    for (int i = 0; i < 8; ++i) {
        auto bit = reader.read_bit();
        ASSERT_TRUE(bit.has_value());
    }
    
    // Try to read one more bit - should fail with ReadFailure
    auto bit = reader.read_bit();
    ASSERT_FALSE(bit.has_value());
    EXPECT_EQ(bit.error(), BitReaderError::ReadFailure);
}

TEST_F(BitReaderTest, ReadByteEndOfStream) {
    buf.buffer = {static_cast<char>(0xAA)};  // Only 1 byte
    bitreader<TestBuffer> reader(buf);
    
    // Read first byte successfully
    auto byte1 = reader.read_byte();
    ASSERT_TRUE(byte1.has_value());
    EXPECT_EQ(byte1.value(), 0xAA);
    
    // Try to read another byte - should fail
    auto byte2 = reader.read_byte();
    ASSERT_FALSE(byte2.has_value());
    EXPECT_EQ(byte2.error(), BitReaderError::ReadFailure);
}

TEST_F(BitReaderTest, ReadBitsEndOfStream) {
    buf.buffer = {static_cast<char>(0xFF), static_cast<char>(0x00)};  // 2 bytes = 16 bits
    bitreader<TestBuffer> reader(buf);
    
    // Read 16 bits successfully
    auto bits1 = reader.read_bits(16);
    ASSERT_TRUE(bits1.has_value());
    
    // Try to read 8 more bits - should fail
    auto bits2 = reader.read_bits(8);
    ASSERT_FALSE(bits2.has_value());
    EXPECT_EQ(bits2.error(), BitReaderError::ReadFailure);
}

TEST_F(BitReaderTest, ReadBitsPartialFailure) {
    buf.buffer = {static_cast<char>(0xFF)};  // Only 1 byte = 8 bits
    bitreader<TestBuffer> reader(buf);
    
    // Try to read 16 bits when only 8 are available - should fail partway through
    auto bits = reader.read_bits(16);
    ASSERT_FALSE(bits.has_value());
    EXPECT_EQ(bits.error(), BitReaderError::ReadFailure);
}

TEST_F(BitReaderTest, ReadByteUnalignedEndOfStream) {
    buf.buffer = {static_cast<char>(0xAA)};  // 1 byte
    bitreader<TestBuffer> reader(buf);
    
    // Read 4 bits, leaving 4 bits in buffer
    auto bits = reader.read_bits(4);
    ASSERT_TRUE(bits.has_value());
    
    // Try to read a full byte - needs current 4 bits + next 4 bits from new byte
    // But there's no next byte, so should fail
    auto byte1 = reader.read_byte();
    ASSERT_FALSE(byte1.has_value());
    EXPECT_EQ(byte1.error(), BitReaderError::ReadFailure);
}

TEST_F(BitReaderTest, ReadEmptyBuffer) {
    // Empty buffer
    bitreader<TestBuffer> reader(buf);
    
    auto bit = reader.read_bit();
    ASSERT_FALSE(bit.has_value());
    EXPECT_EQ(bit.error(), BitReaderError::ReadFailure);
}

TEST_F(BitReaderTest, ReadByteFromEmptyBuffer) {
    // Empty buffer
    bitreader<TestBuffer> reader(buf);
    
    auto byte1 = reader.read_byte();
    ASSERT_FALSE(byte1.has_value());
    EXPECT_EQ(byte1.error(), BitReaderError::ReadFailure);
}

TEST_F(BitReaderTest, ReadBitsFromEmptyBuffer) {
    // Empty buffer
    bitreader<TestBuffer> reader(buf);
    
    auto bits = reader.read_bits(8);
    ASSERT_FALSE(bits.has_value());
    EXPECT_EQ(bits.error(), BitReaderError::ReadFailure);
}

// Test the aligned byte read path (when m_bits_left == 0)
TEST_F(BitReaderTest, ReadByteAligned) {
    buf.buffer = {static_cast<char>(0xAB), static_cast<char>(0xCD)};
    bitreader<TestBuffer> reader(buf);
    
    // First byte read should be aligned (m_bits_left == 0)
    auto byte1 = reader.read_byte();
    ASSERT_TRUE(byte1.has_value());
    EXPECT_EQ(byte1.value(), 0xAB);
    
    // Second byte read should also be aligned
    auto byte2 = reader.read_byte();
    ASSERT_TRUE(byte2.has_value());
    EXPECT_EQ(byte2.value(), 0xCD);
}

// Test reading bits across multiple byte boundaries
TEST_F(BitReaderTest, ReadBitsMultiByteSpanning) {
    buf.buffer = {
        static_cast<char>(0xFF),  // 11111111
        static_cast<char>(0x00),  // 00000000
        static_cast<char>(0xAA),  // 10101010
        static_cast<char>(0x55)   // 01010101
    };
    bitreader<TestBuffer> reader(buf);
    
    // Read 24 bits (3 bytes)
    auto bits = reader.read_bits(24);
    ASSERT_TRUE(bits.has_value());
    EXPECT_EQ(bits.value(), 0xFF00AA);
    
    // Read remaining 8 bits
    auto bits2 = reader.read_bits(8);
    ASSERT_TRUE(bits2.has_value());
    EXPECT_EQ(bits2.value(), 0x55);
}

// Test reading bits when we need to loop through multiple read_byte calls
TEST_F(BitReaderTest, ReadBitsLargeValue) {
    buf.buffer = {
        static_cast<char>(0x12),
        static_cast<char>(0x34),
        static_cast<char>(0x56),
        static_cast<char>(0x78),
        static_cast<char>(0x9A),
        static_cast<char>(0xBC),
        static_cast<char>(0xDE),
        static_cast<char>(0xF0)
    };
    bitreader<TestBuffer> reader(buf);
    
    // Read 64 bits at once - exercises the "bit_count >= 8" loop in read_bits
    auto bits = reader.read_bits(64);
    ASSERT_TRUE(bits.has_value());
    EXPECT_EQ(bits.value(), 0x123456789ABCDEF0ULL);
}

// Test the bit-by-bit reading path in read_bits (when bit_count < 8)
TEST_F(BitReaderTest, ReadBitsSmallValue) {
    buf.buffer = {static_cast<char>(0b10110101)};  // 10110101
    bitreader<TestBuffer> reader(buf);
    
    // Read 3 bits: should get 101
    auto bits1 = reader.read_bits(3);
    ASSERT_TRUE(bits1.has_value());
    EXPECT_EQ(bits1.value(), 0b101);
    
    // Read 5 bits: should get 10101
    auto bits2 = reader.read_bits(5);
    ASSERT_TRUE(bits2.has_value());
    EXPECT_EQ(bits2.value(), 0b10101);
}

// Test error in the middle of reading multiple bytes
TEST_F(BitReaderTest, ReadBitsFailsInMiddleOfByteLoop) {
    buf.buffer = {
        static_cast<char>(0xFF),
        static_cast<char>(0xFF)  // Only 2 bytes
    };
    bitreader<TestBuffer> reader(buf);
    
    // Try to read 24 bits (3 bytes) when only 2 are available
    // Should fail in the byte-reading loop
    auto bits = reader.read_bits(24);
    ASSERT_FALSE(bits.has_value());
    EXPECT_EQ(bits.error(), BitReaderError::ReadFailure);
}

// Test error in the bit-by-bit reading part of read_bits
TEST_F(BitReaderTest, ReadBitsFailsInBitLoop) {
    buf.buffer = {static_cast<char>(0xFF)};  // 8 bits
    bitreader<TestBuffer> reader(buf);
    
    // Read 6 bits successfully
    auto bits1 = reader.read_bits(6);
    ASSERT_TRUE(bits1.has_value());
    
    // Try to read 4 more bits (only 2 available)
    // Should fail in the bit-by-bit loop
    auto bits2 = reader.read_bits(4);
    ASSERT_FALSE(bits2.has_value());
    EXPECT_EQ(bits2.error(), BitReaderError::ReadFailure);
}
