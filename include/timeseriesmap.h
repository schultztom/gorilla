#pragma once
#include <timeseries.h>
#include <shared_mutex>
#include <vector>
#include <unordered_map>
#include <hasher.h>

class timeseriesmap {
public:
    /*gets or creates a timeseries for the given key.
    the key is case-insensitive but case-preserving, this is
    handled using CiHash and CiEq in the underlying map*/
    std::shared_ptr<timeseries> get_or_create(const std::string& key);
    
    /*finds an existing timeseries for the given key, or returns nullptr if not found. 
    The key is case-insensitive but case-preserving, this is handled using CiHash and CiEq in the underlying map*/
    std::shared_ptr<timeseries> find(const std::string& key) const;

    size_t size() const;

private:
    mutable std::shared_mutex m_rw_mutex;
    using MapT = std::unordered_map<std::string, std::shared_ptr<timeseries>, CiHash, CiEq>; // case-insensitive keying
    MapT m_series_map;
};