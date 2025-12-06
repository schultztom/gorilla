#pragma once
#include <vector>
#include <utility>
#include <cstdint>

// Forward declarations
struct VectorBuffer;
template<typename Writer> class BitWriter;
template<typename Writer> class Compressor;

// Handles reading from both completed and in-progress compressed blocks
class CompressedBlockReader {
public:
    // Read from a completed block
    static std::vector<std::pair<int32_t, double>> 
    read_completed_block(VectorBuffer& block_data, int32_t ts_start, int32_t ts_end);
    
    // Read from an in-progress block (requires snapshot + finish marker)
    static std::vector<std::pair<int32_t, double>> 
    read_current_block(
        const VectorBuffer& current_buffer,
        const BitWriter<VectorBuffer>& writer,
        int32_t ts_start, 
        int32_t ts_end
    );
};