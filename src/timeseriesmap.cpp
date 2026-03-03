#include "timeseriesmap.h"

std::shared_ptr<timeseries> timeseriesmap::get_or_create(const std::string& key) {
    {
        std::shared_lock<std::shared_mutex> rg(m_rw_mutex);
        auto it = m_series_map.find(key);
        if (it != m_series_map.end()) 
        {
            return it->second;
        }
    }
    // Upgrade to write lock
    std::unique_lock<std::shared_mutex> wg(m_rw_mutex);
    // Double-check in case another thread created it meanwhile
    auto it = m_series_map.find(key);
    if (it != m_series_map.end()) 
    {
        return it->second;
    }
    // Create new timeseries
    auto ts = std::make_shared<timeseries>(key);
    m_series_map[key] = ts;
    return ts;
}

std::shared_ptr<timeseries> timeseriesmap::find(const std::string& key) const {
    std::shared_lock<std::shared_mutex> rg(m_rw_mutex);
    auto it = m_series_map.find(key);
    if (it != m_series_map.end()) {
        return it->second;
    }
    return nullptr;
}

size_t timeseriesmap::size() const {
    std::shared_lock<std::shared_mutex> rg(m_rw_mutex);
    return m_series_map.size();
}
