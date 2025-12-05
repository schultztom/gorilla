#pragma once
#include "bitwriter.hpp"

template <typename Writer>
class Compressor{
public:
    Compressor(BitWriter<Writer> &out, uint32_t header): m_writer(out), m_header(header)
    {
        m_writer.write_bits(static_cast<uint64_t>(header), 32);
    }

    void Compress(int32_t timestamp, double value)
    {
        if (m_time == 0)
        {
            if (timestamp - static_cast<int32_t>(m_header) < 0)  // Fixed: cast m_header
            {
                timestamp = m_header;
            }
        
            m_delta_time = timestamp - static_cast<int32_t>(m_header);  // Fixed: cast m_header
            m_time = timestamp;
            union {
                double d;
                uint64_t u;
            } converter;
            converter.d = value;
            m_value = converter.u;
            m_writer.write_bits(static_cast<uint64_t>(m_delta_time), m_first_delta_bits); // 14 bits for delta time cannot be further away from the "heading" of this block
            m_writer.write_bits(m_value, 64); // first value stored uncompressed
            return;
        }
        compress(timestamp, value);
    }
    void Finish()
    {
        if (m_time == 0)
        {
            m_writer.write_bits(1 << (m_first_delta_bits - 1), m_first_delta_bits);
            m_writer.write_bits(0, 64);
            m_writer.flush(0);
        }
        // add finish marker
        m_writer.write_bits(0x0F, 4);
        m_writer.write_bits(0xFFFFFFFF, 32);
        m_writer.write_bit(0);
        m_writer.flush(0);
    }
private:
    void compress(int32_t timestamp, double value)
    {
        compressTimestamp(timestamp);
        compressValue(value);
    };

    void compressTimestamp(int32_t timestamp)
    {
        int32_t new_delta = timestamp - m_time;
        int32_t delta_of_delta = new_delta - m_delta_time;

        // Update state
        m_delta_time = new_delta;  // Add this line
        m_time = timestamp;  // Add this line

        // Encode delta_of_delta using variable-length encoding
        if (delta_of_delta == 0)
        {
            m_writer.write_bit(0); // single '0' bit
        }
        else if (delta_of_delta >= -63 && delta_of_delta <= 64)
        {
            m_writer.write_bits(0b10, 2); // '10' bits for 7-bit encoding
            m_writer.write_bits(static_cast<uint64_t>(delta_of_delta & 0x7F), 7);
        }
        else if (delta_of_delta >= -255 && delta_of_delta <= 256)
        {
            m_writer.write_bits(0b110, 3); // '110' bits for 9-bit encoding
            m_writer.write_bits(static_cast<uint64_t>(delta_of_delta & 0x1FF), 9);
        }
        else if (delta_of_delta >= -2047 && delta_of_delta <= 2048)
        {
            m_writer.write_bits(0b1110, 4); // '1110' bits for 12-bit encoding
            m_writer.write_bits(static_cast<uint64_t>(delta_of_delta & 0xFFF), 12);
        }
        else
        {
            m_writer.write_bits(0b1111, 4); // '1111' bit for for 36 bits encoding
            m_writer.write_bits(static_cast<uint64_t>(delta_of_delta), 32);
        }
   }
   
   void compressValue(double value)
   {
        union {
            double d;
            uint64_t u;
        } converter;
        converter.d = value;
        uint64_t new_value = converter.u;
        uint64_t xor_value = m_value ^ new_value;
        m_value = new_value;
        if (xor_value == 0)
        {
            m_writer.write_bit(0); // single '0' bit
            return;
        }
        auto leading_zeros = count_leading_zeros(xor_value);
        auto trailing_zeros = count_trailing_zeros(xor_value);
    
        m_writer.write_bit(1); // XOR is non-zero, store '1' bit first
        
        // Check if this is the first value change
        if (!m_first_value_written) {
            // First value change - must write new block
            m_first_value_written = true;
            m_prev_leading_zeros = leading_zeros;
            m_prev_trailing_zeros = trailing_zeros;
            m_writer.write_bit(1); // Control bit '1' for new block
            m_writer.write_bits(static_cast<uint64_t>(leading_zeros), 5);
            auto significant_bits = 64 - leading_zeros - trailing_zeros;
            m_writer.write_bits(static_cast<uint64_t>(significant_bits), 6);
            m_writer.write_bits((xor_value >> trailing_zeros), significant_bits);
            return;
        }
        
        // Check that the block of meaningful bits falls within the block of previous meaningful bits
        if (leading_zeros >= m_prev_leading_zeros && trailing_zeros >= m_prev_trailing_zeros)
        {
            // Control bit '0' - reuse previous block
            m_writer.write_bit(0);
            // Store meaningful bits using previous block position
            int significant_bits = 64 - m_prev_leading_zeros - m_prev_trailing_zeros;
            m_writer.write_bits((xor_value >> m_prev_trailing_zeros), significant_bits);
            return;
        }
        
        // Need new block
        m_prev_leading_zeros = leading_zeros;
        m_prev_trailing_zeros = trailing_zeros;
        // Control bit '1'
        m_writer.write_bit(1);
        // Store leading zeros count in 5 bits
        m_writer.write_bits(static_cast<uint64_t>(leading_zeros), 5);
        auto significant_bits = 64 - leading_zeros - trailing_zeros;
        // Store meaningful bits length in 6 bits
        m_writer.write_bits(static_cast<uint64_t>(significant_bits), 6);
        // Store the meaningful bits
        m_writer.write_bits((xor_value >> trailing_zeros), significant_bits);    
    }
// Helper function to count leading zeros in a 64-bit value
int count_leading_zeros(uint64_t value) {  // Fixed: use uint64_t
    if (value == 0) return 64;
    
    #ifdef _MSC_VER
    unsigned long index;
    _BitScanReverse64(&index, value);
    return 63 - index;
    #else
    return __builtin_clzll(value);
    #endif
}

// Helper function to count trailing zeros in a 64-bit value
int count_trailing_zeros(uint64_t value) {  // Fixed: use uint64_t
    if (value == 0) return 64;
    
    #ifdef _MSC_VER
    unsigned long index;
    _BitScanForward64(&index, value);
    return index;
    #else
    return __builtin_ctzll(value);
    #endif
}
private:
    static constexpr size_t m_first_delta_bits{14};
    BitWriter<Writer> m_writer;
    int32_t m_header;
    int32_t m_time{0};
    int32_t m_delta_time{0};
    uint64_t m_value{0};
    uint8_t m_prev_leading_zeros{0};
    uint8_t m_prev_trailing_zeros{0};
    bool m_first_value_written{false};  // Add flag to track first value change
};