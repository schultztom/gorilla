#include "timeseries.h"
#include "compressed_block_reader.h"
#include "bitwriter.hpp"
#include "compressor.hpp"
#include <mutex>

// VectorBuffer implementation
void VectorBuffer::write(char c) {
    buffer.push_back(c);
}

bool VectorBuffer::read(char &c) {
    if(read_pos >= buffer.size()) {
        return false;
    }
    c = buffer[read_pos++];
    return true;
}

void VectorBuffer::reset_read() {
    read_pos = 0;
}

// CompressedBlock implementation
CompressedBlock::CompressedBlock(uint32_t ts, VectorBuffer buf) 
    : start_timestamp(ts), data(std::move(buf)) {}

// timeseries implementation
timeseries::timeseries(std::string key)
    : m_key_original(std::move(key)), 
      m_current_block_start(0),
      m_current_writer(nullptr),
      m_current_compressor(nullptr) {}

timeseries::~timeseries() = default;

void timeseries::append(int32_t timestamp, double value) {
    std::lock_guard<spinlock> lock(m_lock);
    
    // Determine which 2-hour block this timestamp belongs to
    uint32_t block_start = align_to_2hour_block(timestamp);
    
    // If we don't have a current block or timestamp is in a new block
    if (!m_current_compressor || block_start != m_current_block_start) {
        rotate_block(block_start);
    }
    
    // Compress the point into the current block
    m_current_compressor->Compress(timestamp, value);
}

std::vector<std::pair<int32_t, double>> timeseries::read_range(int32_t ts_start, int32_t ts_end) {
    std::lock_guard<spinlock> lock(m_lock);
    std::vector<std::pair<int32_t, double>> results;
    
    // Read from completed blocks
    for (auto& block : m_completed_blocks) {
        if (block.start_timestamp + TWO_HOURS < static_cast<uint32_t>(ts_start)) continue;
        if (block.start_timestamp > static_cast<uint32_t>(ts_end)) break;
        
        auto block_results = CompressedBlockReader::read_completed_block(
            block.data, ts_start, ts_end
        );
        results.insert(results.end(), block_results.begin(), block_results.end());
    }
    
    // Read from current (in-progress) block
    if (m_current_compressor && m_current_buffer && m_current_writer) {
        if (m_current_block_start <= static_cast<uint32_t>(ts_end)) {
            auto current_results = CompressedBlockReader::read_current_block(
                *m_current_buffer, *m_current_writer, ts_start, ts_end
            );
            results.insert(results.end(), current_results.begin(), current_results.end());
        }
    }
    
    return results;
}

const std::string& timeseries::key() const {
    return m_key_original;
}

uint32_t timeseries::align_to_2hour_block(int32_t timestamp) {
    return (timestamp / TWO_HOURS) * TWO_HOURS;
}

void timeseries::rotate_block(uint32_t new_block_start) {
    // Finish current block if exists
    if (m_current_compressor) {
        m_current_compressor->Finish();
        m_completed_blocks.emplace_back(m_current_block_start, std::move(*m_current_buffer));
    }
    
    // Start new block
    m_current_block_start = new_block_start;
    m_current_buffer = std::make_unique<VectorBuffer>();
    m_current_writer = std::make_unique<BitWriter<VectorBuffer>>(*m_current_buffer);
    m_current_compressor = std::make_unique<Compressor<VectorBuffer>>(*m_current_writer, new_block_start);
}