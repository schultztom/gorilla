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
            for(int i = 7; i >=0; --i){
                write_bit((u8 >> i) & 1);
            }
        }
    }
    void write_bits(const uint64_t u64, size_t bit_count){
        uint64_t data = u64 << (64 - bit_count);
        size_t nbits = bit_count;
        for (; nbits>=8; nbits-=8){
            write_byte((data >> 56) & 0xFF);
            data <<= 8;
        }
        for(;nbits > 0; --nbits){
            write_bit((data >> 63) & 1);
            data <<=1;
        }
     }
     void flush(uint8_t padbit){
        while(m_bits_left < 8){
            write_bit(padbit);
        }
     }
};
