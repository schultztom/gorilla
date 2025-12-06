#pragma once
#include "bitreader.hpp"
#include <format>
#include <optional>

struct timevalue{
    int32_t time;
    double value;
};

struct decompressor_error{
    BitReaderError code;
    std::string message;
};


template <typename Reader>
class decompressor{
public:
    decompressor(bitreader<Reader> &in): m_reader(in) 
    {
        auto header = m_reader.read_bits(32);
        if(!header){
            throw std::runtime_error("Failed to read header");
        }
        m_header = static_cast<uint32_t>(header.value());
    }
    auto decompress_first() -> std::expected<timevalue, decompressor_error>
    {
        auto delta = m_reader.read_bits(m_first_delta_bits);
        if(!delta){
            return std::unexpected(decompressor_error{delta.error(), std::format("Failed to read bits: {}", delta.error())});
        }
        if (delta.value() == ((1ULL << m_first_delta_bits) - 1))  // Fixed: use 1ULL
        {
            //special case for no data - return EndOfStream error
            return std::unexpected(decompressor_error{BitReaderError::EndOfStream, "Empty stream - no data"});
        }
        auto value = m_reader.read_bits(64);
        if(!value){
            return std::unexpected(decompressor_error{value.error(), std::format("Failed to read bits: {}", value.error())});
        }
        m_delta_time = static_cast<int32_t>(delta.value());
        m_time = static_cast<int32_t>(m_header) + m_delta_time;  // Fixed: cast m_header
        m_value = value.value();
        // Use union for proper bit reinterpretation
        union {
            uint64_t u;
            double d;
        } converter;
        converter.u = m_value;
        return timevalue{m_time, converter.d};
    }

    auto decompress_next() -> std::expected<timevalue, decompressor_error>
    {
        auto time = decompress_timestamp();
        if(!time){
            return std::unexpected(time.error());  // Just return the error as-is
        }
        auto value = decompress_value();
        if(!value){
            return std::unexpected(value.error());  // Just return the error as-is
        }
        return timevalue{static_cast<int32_t>(time.value()), value.value()};
    }

    auto decompress_timestamp() -> std::expected<uint32_t, decompressor_error>
    {
        auto delta_of_delta_bits = decompress_delta_of_delta_timestamp_bits();
        if(!delta_of_delta_bits){
            return std::unexpected(delta_of_delta_bits.error());
        }
        if (delta_of_delta_bits.value() == 0)
        {
            // no change
            m_time += m_delta_time;
            return static_cast<uint32_t>(m_time);
        }
        auto value = m_reader.read_bits(delta_of_delta_bits.value());
        if(!value){
            return std::unexpected(decompressor_error{value.error(), "Failed to read bits for delta_of_delta value."});
        }

        // Check for end marker FIRST before sign conversion
        if (delta_of_delta_bits.value() == 32 && value.value() == 0xFFFFFFFF)
        {
            // finish marker
            return std::unexpected(decompressor_error{BitReaderError::EndOfStream, "End of stream reached"});
        }
        
        int32_t dod = 0;
        // Check if we need to sign-extend (value is negative in two's complement)
        if (value.value() & (1ULL << (delta_of_delta_bits.value() - 1))) 
        {
            // Sign extend: OR with all 1s in upper bits
            uint64_t sign_extended = value.value() | (~0ULL << delta_of_delta_bits.value());
            dod = static_cast<int32_t>(sign_extended);
        }
        else
        {
            dod = static_cast<int32_t>(value.value());
        }
        
        m_delta_time += dod;
        m_time += m_delta_time;
        return static_cast<uint32_t>(m_time);
    }

    auto decompress_delta_of_delta_timestamp_bits() -> std::expected<int32_t, decompressor_error>
    {
        auto first_bit = m_reader.read_bit();
        if (!first_bit) {
            return std::unexpected(decompressor_error{first_bit.error(), "Failed to read first bit"});
        }
        
        if (!first_bit.value()) {
            return 0;  // '0' = no change
        }
        
        auto second_bit = m_reader.read_bit();
        if (!second_bit) {
            return std::unexpected(decompressor_error{second_bit.error(), "Failed to read second bit"});
        }
        
        if (!second_bit.value()) {
            return 7;  // '10' = 7 bits
        }
        
        auto third_bit = m_reader.read_bit();
        if (!third_bit) {
            return std::unexpected(decompressor_error{third_bit.error(), "Failed to read third bit"});
        }
        
        if (!third_bit.value()) {
            return 9;  // '110' = 9 bits
        }
        
        auto fourth_bit = m_reader.read_bit();
        if (!fourth_bit) {
            return std::unexpected(decompressor_error{fourth_bit.error(), "Failed to read fourth bit"});
        }
        
        if (!fourth_bit.value()) {
            return 12;  // '1110' = 12 bits
        }
        
        return 32;  // '1111' = 32 bits
    }
    auto decompress_value() -> std::expected<double, decompressor_error>
    {
        auto first_bit = m_reader.read_bit();
        if(!first_bit){
            return std::unexpected(decompressor_error{first_bit.error(), "Failed to read first control bit"});
        }
        
        if (!first_bit.value()) {
            // '0' = value unchanged
            union {
                uint64_t u;
                double d;
            } converter;
            converter.u = m_value;
            return converter.d;
        }
        
        // First bit is '1', read second control bit
        auto second_bit = m_reader.read_bit();
        if(!second_bit){
            return std::unexpected(decompressor_error{second_bit.error(), "Failed to read second control bit"});
        }
        
        if (second_bit.value()) {
            // '11' = new block, read leading and trailing zeros
            auto leading_zeros_bits = m_reader.read_bits(5);
            if(!leading_zeros_bits){
                return std::unexpected(decompressor_error{leading_zeros_bits.error(), "Failed to read leading zeros"});
            }
            auto meaningful_bits = m_reader.read_bits(6);
            if(!meaningful_bits){
                return std::unexpected(decompressor_error{meaningful_bits.error(), "Failed to read meaningful bits"});
            }
           
            m_prev_leading_zeros = static_cast<uint8_t>(leading_zeros_bits.value());
            m_prev_trailing_zeros = 64 - static_cast<uint8_t>(meaningful_bits.value()) - m_prev_leading_zeros;  // Fixed: calculate trailing from meaningful
        }
        
        // '10' = reuse previous block position, or we just set new block position above
        auto valuebits = m_reader.read_bits(64 - m_prev_leading_zeros - m_prev_trailing_zeros);
        if(!valuebits){
            return std::unexpected(decompressor_error{valuebits.error(), "Failed to read value bits"});
        }
        
        uint64_t xor_value = valuebits.value() << m_prev_trailing_zeros;
        m_value ^= xor_value;
        
        union {
            uint64_t u;
            double d;
        } converter;
        converter.u = m_value;
        return converter.d;
    }
 private:
    static constexpr size_t m_first_delta_bits{14};
    bitreader<Reader> &m_reader;
    uint32_t m_header{0};
    int32_t m_time{0};
    int32_t m_delta_time{0};
    uint64_t m_value{0};
    uint8_t m_prev_leading_zeros{0};
    uint8_t m_prev_trailing_zeros{0};
};

template <typename Reader>
class decompressor_iterator{
public:
    decompressor_iterator(decompressor<Reader> &decomp): m_decompressor(decomp) {}
    std::pair<uint32_t, double> at() const {
        return {m_timestamp, m_value};
    }
    std::optional<BitReaderError> error_code() const {
        return m_error_code;
    }
    bool next() 
    {
        if (m_timestamp == 0)
        {
            auto timevalue = m_decompressor.decompress_first();
            if (timevalue)
            {
                m_timestamp = timevalue->time;
                m_value = timevalue->value;
                m_error_code = std::nullopt;
            }
            else
            {
                m_error_code = timevalue.error().code;
            }
        }
        else
        {
            auto timevalue = m_decompressor.decompress_next();
            if (timevalue)
            {
                m_timestamp = timevalue->time;
                m_value = timevalue->value;
                m_error_code = std::nullopt;
            }
            else
            {
                m_error_code = timevalue.error().code;
            }
        }
        return !m_error_code.has_value();
    }   
private:
    decompressor<Reader> &m_decompressor;
    uint32_t m_timestamp{0};
    double m_value{0.0};
    std::optional<BitReaderError> m_error_code{std::nullopt};
};