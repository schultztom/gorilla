
#include <expected>

enum class BitReaderError{
    ReadFailure,
    EndOfStream
};

namespace std
{
    template <typename CharT>
    struct formatter<BitReaderError, CharT>
    {
        constexpr auto parse(auto& pc)  // Make constexpr
        {
            return pc.begin();
        }
        
        auto format(const BitReaderError& e, auto& ctx) const
        {
            std::string_view error;
            switch(e)
            {
                case BitReaderError::ReadFailure:
                    error = "Read Failure";
                    break;
                case BitReaderError::EndOfStream:
                    error = "End of Stream";
                    break;
                default:
                    error = "Unknown Error";
            }
            return std::format_to(ctx.out(), "BitReader error: {}", error);
        }
    };
}

template <typename Reader>
class bitreader{
public:
    bitreader(Reader &in): m_reader(in) {}
    auto read_bit() -> std::expected<bool, BitReaderError>{
        if(m_bits_left == 0){
            auto error = m_reader.read(m_buffer);
            if(!error){
                return std::unexpected(BitReaderError::ReadFailure);
            }
            m_bits_left = 8;
        }
        bool bit = (m_buffer >> (m_bits_left -1)) & 1;
        m_bits_left--;
        return bit;
    }
    auto read_byte() -> std::expected<uint8_t, BitReaderError>
    {
        if (m_bits_left == 0){
            auto error = m_reader.read(m_buffer);
            if(!error){
                return std::unexpected(BitReaderError::ReadFailure);
            }
            return static_cast<uint8_t>(m_buffer);
        }
        char buffer = m_buffer;
        auto error = m_reader.read(m_buffer);
        if(!error){
            return std::unexpected(BitReaderError::ReadFailure);
        }
        buffer |= (m_buffer >> m_bits_left);
        m_buffer <<= (8 - m_bits_left);
        return static_cast<uint8_t>(buffer);
     }

    auto read_bits(size_t bit_count) -> std::expected<uint64_t, BitReaderError>
    {
        uint64_t value{0};
        for (; bit_count >= 8; bit_count -=8){
            auto byte = read_byte();
            if(!byte){
                return std::unexpected(byte.error());
            }
            value = (value << 8) | *byte;
        }
        for(; bit_count >0; --bit_count){
            auto bit = read_bit();
            if(!bit){
                return std::unexpected(bit.error());
            }
            value = (value <<1) | (*bit ? 1 : 0);
        }
        return value;
    }
private:
    Reader &m_reader;
    char m_buffer{0};
    uint8_t m_bits_left{0};
};