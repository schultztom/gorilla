#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <memory>
#include <utility>
#include "spinlock.h"

// Forward declarations
template<typename Writer> class BitWriter;
template<typename Writer> class Compressor;
class CompressedBlockReader;

// Simple buffer that writes to a vector
struct VectorBuffer {
    std::vector<char> buffer;
    size_t read_pos{0};
    
    void write(char c);
    bool read(char &c);
    void reset_read();
};

// Represents a completed 2-hour block of compressed data
struct CompressedBlock {
    uint32_t start_timestamp;  // Block start time (2-hour aligned)
    VectorBuffer data;         // Compressed bytes
    
    CompressedBlock(uint32_t ts, VectorBuffer buf);
};

class timeseries {
public:
    explicit timeseries(std::string key);
    ~timeseries();  // Needed for unique_ptr with forward-declared types
    
    // Append a data point
    void append(int32_t timestamp, double value);
    
    // Read data points in a time range
    std::vector<std::pair<int32_t, double>> read_range(int32_t ts_start, int32_t ts_end);
    
    const std::string& key() const;
    
private:
    friend class CompressedBlockReader;  // Allow access to internal state
    
    static constexpr uint32_t TWO_HOURS = 2 * 3600;  // 2 hours in seconds
    
    // Align timestamp to 2-hour block boundary
    static uint32_t align_to_2hour_block(int32_t timestamp);
    
    // Start a new compressed block and archive the current one
    void rotate_block(uint32_t new_block_start);
    
    std::string m_key_original;  // case-preserving
    mutable spinlock m_lock;
    
    // Current (in-progress) 2-hour block
    uint32_t m_current_block_start;
    std::unique_ptr<VectorBuffer> m_current_buffer;
    std::unique_ptr<BitWriter<VectorBuffer>> m_current_writer;
    std::unique_ptr<Compressor<VectorBuffer>> m_current_compressor;
    
    // Completed 2-hour blocks (kept in memory, can be persisted to disk)
    std::vector<CompressedBlock> m_completed_blocks;
};