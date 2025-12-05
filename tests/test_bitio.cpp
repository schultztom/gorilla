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
