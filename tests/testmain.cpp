#include <bitset>
#include <iostream>
#include <vector>
#include <cassert>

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
    
    void print_hex() {
        std::cout << "Hex: ";
        for(auto c : buffer) {
            printf("%02X ", static_cast<unsigned char>(c));
        }
        std::cout << "\n";
    }
    
    void print_binary() {
        std::cout << "Binary: ";
        for(auto c : buffer) {
            std::bitset<8> bits{static_cast<unsigned char>(c)};
            std::cout << bits;
        }
        std::cout << "\n";
    }
};

void test_write_single_bits() {
    std::cout << "\n=== Test: Write single bits ===\n";
    TestBuffer buf;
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
    
    buf.print_binary();
    buf.print_hex();
    std::cout << "Expected: AA (10101010)\n";
    assert(buf.buffer.size() == 1);
    assert(static_cast<uint8_t>(buf.buffer[0]) == 0xAA);
    std::cout << "PASSED\n";
}

void test_write_partial_byte() {
    std::cout << "\n=== Test: Write partial byte (5 bits) ===\n";
    TestBuffer buf;
    BitWriter<TestBuffer> writer(buf);
    
    // Write 5 bits: 10101
    writer.write_bit(1);
    writer.write_bit(0);
    writer.write_bit(1);
    writer.write_bit(0);
    writer.write_bit(1);
    writer.flush(0);
    
    buf.print_binary();
    buf.print_hex();
    std::cout << "Expected: A8 (10101000)\n";
    assert(buf.buffer.size() == 1);
    assert(static_cast<uint8_t>(buf.buffer[0]) == 0xA8);
    std::cout << "PASSED\n";
}

void test_write_bits_function() {
    std::cout << "\n=== Test: Write bits function ===\n";
    TestBuffer buf;
    BitWriter<TestBuffer> writer(buf);
    
    // Write 14 bits: value 10 = 00000000001010
    writer.write_bits(10, 14);
    writer.flush(0);
    
    buf.print_binary();
    buf.print_hex();
    std::cout << "Expected: 00 28 (0000000000101000)\n";
    assert(buf.buffer.size() == 2);
    assert(static_cast<uint8_t>(buf.buffer[0]) == 0x00);
    assert(static_cast<uint8_t>(buf.buffer[1]) == 0x28);
    std::cout << "PASSED\n";
}

void test_write_mixed() {
    std::cout << "\n=== Test: Write mixed bits and bytes ===\n";
    TestBuffer buf;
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
    
    buf.print_binary();
    buf.print_hex();
    // Total: 3+8+5 = 16 bits = 2 bytes exactly
    // Byte 0: 10111001 = 0xB9
    // Byte 1: 10011111 = 0x9F
    std::cout << "Expected: B9 9F\n";
    assert(buf.buffer.size() == 2);
    assert(static_cast<uint8_t>(buf.buffer[0]) == 0xB9);
    assert(static_cast<uint8_t>(buf.buffer[1]) == 0x9F);
    std::cout << "PASSED\n";
}

void test_read_single_bits() {
    std::cout << "\n=== Test: Read single bits ===\n";
    TestBuffer buf;
    buf.buffer = {static_cast<char>(0xAA)};  // 10101010
    bitreader<TestBuffer> reader(buf);
    
    auto b0 = reader.read_bit();
    auto b1 = reader.read_bit();
    auto b2 = reader.read_bit();
    auto b3 = reader.read_bit();
    auto b4 = reader.read_bit();
    auto b5 = reader.read_bit();
    auto b6 = reader.read_bit();
    auto b7 = reader.read_bit();
    
    assert(b0.value() == 1);
    assert(b1.value() == 0);
    assert(b2.value() == 1);
    assert(b3.value() == 0);
    assert(b4.value() == 1);
    assert(b5.value() == 0);
    assert(b6.value() == 1);
    assert(b7.value() == 0);
    
    std::cout << "Read: " << b0.value() << b1.value() << b2.value() << b3.value() 
              << b4.value() << b5.value() << b6.value() << b7.value() << "\n";
    std::cout << "Expected: 10101010\n";
    std::cout << "PASSED\n";
}

void test_read_bits_aligned() {
    std::cout << "\n=== Test: Read bits aligned (8 bits) ===\n";
    TestBuffer buf;
    buf.buffer = {static_cast<char>(0xFF)};
    bitreader<TestBuffer> reader(buf);
    
    auto value = reader.read_bits(8);
    assert(value.value() == 0xFF);
    
    std::cout << "Read: 0x" << std::hex << value.value() << std::dec << "\n";
    std::cout << "Expected: 0xFF\n";
    std::cout << "PASSED\n";
}

void test_read_bits_unaligned() {
    std::cout << "\n=== Test: Read bits unaligned (14 bits) ===\n";
    TestBuffer buf;
    buf.buffer = {0x00, 0x28};  // 00000000 00101000
    bitreader<TestBuffer> reader(buf);
    
    auto value = reader.read_bits(14);
    std::cout << "Read: " << value.value() << "\n";
    std::cout << "Expected: 10 (binary: 00000000001010)\n";
    assert(value.value() == 10);
    std::cout << "PASSED\n";
}

void test_read_partial_then_byte() {
    std::cout << "\n=== Test: Read partial bits then byte ===\n";
    TestBuffer buf;
    buf.buffer = {0x00, 0x28, static_cast<char>(0xFF)};  // 00000000 00101000 11111111
    bitreader<TestBuffer> reader(buf);
    
    // Read 14 bits (value 10)
    auto value1 = reader.read_bits(14);
    assert(value1.value() == 10);
    std::cout << "Read 14 bits: " << value1.value() << " OK\n";
    
    // Now we're at bit 14, which is bit 6 of byte 1
    // Remaining 2 bits in byte 1: 00
    // Next byte is 0xFF
    // Should read: 00 111111 = 0x3F for first 8 bits
    auto byte1 = reader.read_byte();
    std::cout << "Read byte: 0x" << std::hex << (int)byte1.value() << std::dec << "\n";
    std::cout << "Expected: 0x3F (00111111)\n";
    assert(byte1.value() == 0x3F);
    std::cout << "PASSED\n";
}

void test_read_64bit_value() {
    std::cout << "\n=== Test: Read 64-bit value unaligned ===\n";
    TestBuffer buf;
    // Write 14 bits (value 10), then 64 bits (value 1.0 = 0x3FF0000000000000)
    BitWriter<TestBuffer> writer(buf);
    writer.write_bits(10, 14);
    writer.write_bits(0x3FF0000000000000ULL, 64);
    writer.flush(0);
    
    buf.print_hex();
    buf.reset_read();
    
    bitreader<TestBuffer> reader(buf);
    auto delta = reader.read_bits(14);
    assert(delta.value() == 10);
    std::cout << "Read delta: " << delta.value() << " OK\n";
    
    auto value = reader.read_bits(64);
    std::cout << "Read value: 0x" << std::hex << value.value() << std::dec << "\n";
    std::cout << "Expected: 0x3FF0000000000000\n";
    assert(value.value() == 0x3FF0000000000000ULL);
    
    // Convert to double
    union {
        uint64_t u;
        double d;
    } converter;
    converter.u = value.value();
    std::cout << "As double: " << converter.d << "\n";
    std::cout << "Expected: 1.0\n";
    assert(converter.d == 1.0);
    std::cout << "PASSED\n";
}

void test_roundtrip_various_values() {
    std::cout << "\n=== Test: Round-trip various values ===\n";
    
    struct TestCase {
        uint64_t value;
        size_t bits;
        const char* name;
    };
    
    TestCase cases[] = {
        {0, 1, "zero"},
        {1, 1, "one"},
        {0x0F, 4, "0x0F (4 bits)"},
        {0xFF, 8, "0xFF (8 bits)"},
        {0x1234, 16, "0x1234 (16 bits)"},
        {0x12345678, 32, "0x12345678 (32 bits)"},
        {0x123456789ABCDEF0ULL, 64, "0x123456789ABCDEF0 (64 bits)"},
    };
    
    for (const auto& tc : cases) {
        TestBuffer buf;
        BitWriter<TestBuffer> writer(buf);
        writer.write_bits(tc.value, tc.bits);
        writer.flush(0);
        
        buf.reset_read();
        bitreader<TestBuffer> reader(buf);
        auto result = reader.read_bits(tc.bits);
        
        std::cout << "Test " << tc.name << ": ";
        if (result.value() == tc.value) {
            std::cout << "PASSED\n";
        } else {
            std::cout << "FAILED (expected 0x" << std::hex << tc.value 
                      << ", got 0x" << result.value() << std::dec << ")\n";
            assert(false);
        }
    }
}

void test_write_read_sequence() {
    std::cout << "\n=== Test: Write and read sequence ===\n";
    TestBuffer buf;
    BitWriter<TestBuffer> writer(buf);
    
    // Simulate writing timestamp and value like in compressor
    writer.write_bits(0x60B62140, 32);  // header
    writer.write_bits(30, 14);           // delta
    writer.write_bits(0x4028000000000000ULL, 64);  // value 12.0
    writer.flush(0);
    
    buf.print_hex();
    buf.reset_read();
    
    bitreader<TestBuffer> reader(buf);
    auto header = reader.read_bits(32);
    auto delta = reader.read_bits(14);
    auto value = reader.read_bits(64);
    
    std::cout << "Header: 0x" << std::hex << header.value() << std::dec << "\n";
    std::cout << "Delta: " << delta.value() << "\n";
    std::cout << "Value: 0x" << std::hex << value.value() << std::dec << "\n";
    
    assert(header.value() == 0x60B62140);
    assert(delta.value() == 30);
    assert(value.value() == 0x4028000000000000ULL);
    
    union {
        uint64_t u;
        double d;
    } converter;
    converter.u = value.value();
    std::cout << "Value as double: " << converter.d << "\n";
    assert(converter.d == 12.0);
    
    std::cout << "PASSED\n";
};

struct MyWriter{
    std::vector<char> buffer;
    size_t read_pos{0};  // Add read position
    
    void write(char c){
        buffer.push_back(c);
    }
    
    void PrintBuffer(){
        for(auto c : buffer){
            std::bitset<8> bits{static_cast<unsigned char>(c)};
            std::cout << bits;
        }
        std::cout << "\n";
    }
    
    bool read(char &c){
        if(read_pos >= buffer.size()){
            return false;
        }
        c = buffer[read_pos++];  // Use index instead of erasing
        return true;
    }  

};

int main() {
    std::cout << "========================================\n";
    std::cout << "  Bit I/O Tests\n";
    std::cout << "========================================\n";
    
    test_write_single_bits();
    test_write_partial_byte();
    test_write_bits_function();
    test_write_mixed();
    test_read_single_bits();
    test_read_bits_aligned();
    test_read_bits_unaligned();
    test_read_partial_then_byte();
    test_read_64bit_value();
    test_roundtrip_various_values();
    test_write_read_sequence();
    
    std::cout << "\n========================================\n";
    std::cout << "  All tests passed!\n";
    std::cout << "========================================\n";
    
    MyWriter out;
    BitWriter<MyWriter> bit_writer(out);
    Compressor<MyWriter> compressor(bit_writer, 1622548800); // Example header timestamp
    compressor.Compress(1622548830, 12.0);  // First data point (t=30)
    compressor.Compress(1622548860, 12.5);  // Second data point (t=60, delta=30, dod=0)
    compressor.Compress(1622548890, 13.0);  // Add third data point (t=90, delta=30, dod=0)
    compressor.Finish();
    out.PrintBuffer();

    bitreader<MyWriter> bit_reader(out);
    decompressor<MyWriter> decompressor(bit_reader);
    auto first = decompressor.decompress_first();
    if(first){
        std::cout << "First: " << first->time << ", " << first->value << "\n";
    } else {
        std::cout << "Error decompressing first: " << first.error().message << "\n";
    }   
    while (true) {
        auto next = decompressor.decompress_next();
        if (next) {
            std::cout << "Next: " << next->time << ", " << next->value << "\n";
        } else {
            if (next.error().code == BitReaderError::EndOfStream) {
                std::cout << "End of stream reached.\n";
            } else {
                std::cout << "Error decompressing next: " << next.error().message << "\n";
            }
            break;
        }
    }

    return 0;
}