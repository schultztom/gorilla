#pragma once

template<typename Writer>
class BitWriter
{
    Writer &m_out;
    char m_buffer{0};
    uint8_t m_bits_left{8};
    
public:
    BitWriter(Writer& out): m_out(out){}

    void write_bit(bool bit){
        if(bit)
        {
            m_buffer |= 1 << (m_bits_left-1);
        }
        m_bits_left--;
        if(m_bits_left == 0){
            m_out.write(m_buffer);
            m_buffer = 0;
            m_bits_left = 8;
        }
    }
    
    void write_byte(const uint8_t u8){
        if(m_bits_left == 8){
            m_out.write(u8);
        } else {
            // Write high bits to current buffer
            m_buffer |= (u8 >> (8 - m_bits_left));
            m_out.write(m_buffer);
            
            // Save low bits for next buffer
            m_buffer = u8 << m_bits_left;
        }
    }
    
    void write_bits(const uint64_t u64, size_t bit_count){
        // Write bit by bit from MSB
        for (size_t i = 0; i < bit_count; ++i) {
            bool bit = (u64 >> (bit_count - 1 - i)) & 1;
            write_bit(bit);
        }
    }
    
    void flush(uint8_t padbit){
        while(m_bits_left < 8){
            write_bit(padbit);
        }
    }
    
    // Accessors for internal state (needed for snapshotting)
    char get_buffer() const { return m_buffer; }
    uint8_t get_bits_left() const { return m_bits_left; }
};
