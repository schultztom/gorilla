#include "compressed_block_reader.h"
#include "timeseries.h"
#include "bitreader.hpp"
#include "decompressor.hpp"
#include "bitwriter.hpp"

std::vector<std::pair<int32_t, double>> 
CompressedBlockReader::read_completed_block(VectorBuffer& block_data, int32_t ts_start, int32_t ts_end) {
    std::vector<std::pair<int32_t, double>> results;
    
    block_data.reset_read();
    bitreader<VectorBuffer> reader(block_data);
    decompressor<VectorBuffer> decomp(reader);
    
    auto first = decomp.decompress_first();
    if (first.has_value() && first->time >= ts_start && first->time <= ts_end) {
        results.push_back({first->time, first->value});
    }
    
    while (true) {
        auto next = decomp.decompress_next();
        if (!next.has_value()) break;
        if (next->time >= ts_start && next->time <= ts_end) {
            results.push_back({next->time, next->value});
        }
        if (next->time > ts_end) break;
    }
    
    return results;
}

std::vector<std::pair<int32_t, double>> 
CompressedBlockReader::read_current_block(
    const VectorBuffer& current_buffer,
    const BitWriter<VectorBuffer>& writer,
    int32_t ts_start, 
    int32_t ts_end
) {
    std::vector<std::pair<int32_t, double>> results;
    
    // The simplest approach: just finish the compressor properly by calling Finish() internally
    // But we can't do that without modifying the original compressor state
    
    // Instead, we need to manually add the finish marker bits
    // The challenge is that Compressor may have written partial bits that are already flushed
    
    // Create temp buffer and manually write the finish sequence using a Compressor
    // This ensures bit-perfect compatibility
    VectorBuffer temp_buffer;
    temp_buffer.buffer = current_buffer.buffer;
    
    // Create a BitWriter that continues from where current_buffer ends
    BitWriter<VectorBuffer> temp_writer(temp_buffer);
    
    // Get the current writer's unflushed state
    uint8_t bits_left = writer.get_bits_left();
    char partial_byte = writer.get_buffer();
    
    // Advance the temp_writer to consume existing data
    // We need to "skip" all the bytes already in current_buffer
    // This is tricky because BitWriter starts at position 0
    
    // Better approach: Create continuation buffer, then concatenate
    VectorBuffer continuation_buffer;
    BitWriter<VectorBuffer> continuation_writer(continuation_buffer);
    
    // Write unflushed bits first
    if (bits_left < 8) {
        uint8_t bits_used = 8 - bits_left;
        for (uint8_t i = 0; i < bits_used; ++i) {
            bool bit = (partial_byte >> (7 - i)) & 1;
            continuation_writer.write_bit(bit);
        }
    }
    
    // Write finish marker: 4 bits (0x0F) + 32 bits (0xFFFFFFFF) + 1 bit (0)
    continuation_writer.write_bits(0x0F, 4);
    continuation_writer.write_bits(0xFFFFFFFF, 32);
    continuation_writer.write_bit(0);
    continuation_writer.flush(0);
    
    // Concatenate
    temp_buffer.buffer.insert(
        temp_buffer.buffer.end(),
        continuation_buffer.buffer.begin(),
        continuation_buffer.buffer.end()
    );
    
    temp_buffer.reset_read();
    
    // Decompress the snapshot
    bitreader<VectorBuffer> reader(temp_buffer);
    decompressor<VectorBuffer> decomp(reader);
    
    auto first = decomp.decompress_first();
    if (first.has_value() && first->time >= ts_start && first->time <= ts_end) {
        results.push_back({first->time, first->value});
    }
    
    while (true) {
        auto next = decomp.decompress_next();
        if (!next.has_value()) break;
        if (next->time >= ts_start && next->time <= ts_end) {
            results.push_back({next->time, next->value});
        }
        if (next->time > ts_end) break;
    }
    
    return results;
}