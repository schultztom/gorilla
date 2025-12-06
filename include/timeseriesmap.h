#pragma once
#include <timeseries.h>
#include <shared_mutex>
#include <vector>
#include <unordered_map>
#include <hasher.h>
class timeseriesmap{
public:
/*gets or creates a timeseries for the given key.
the key is case-insensitive but case-preserving, this is
handled using CiHash and CiEq in the underlying map*/
    std::shared_ptr<timeseries> get_or_create(const std::string& key) {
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
/*finds an existing timeseries for the given key, or returns nullptr if not found. 
The key is case-insensitive but case-preserving, this is handled using CiHash and CiEq in the underlying map*/
    std::shared_ptr<timeseries> find(const std::string& key) const {
        std::shared_lock<std::shared_mutex> rg(m_rw_mutex);
        auto it = m_series_map.find(key);
        if (it != m_series_map.end()) {
            return it->second;
        }
        return nullptr;
    }

    size_t size() const {
        std::shared_lock<std::shared_mutex> rg(m_rw_mutex);
        return m_series_map.size();
    }

private:
    mutable std::shared_mutex m_rw_mutex;
    using MapT = std::unordered_map<std::string, std::shared_ptr<timeseries>, CiHash, CiEq>; // case-insensitive keying
    MapT m_series_map;
//    std::vector<std::shared_ptr<timeseries>> m_series;
};