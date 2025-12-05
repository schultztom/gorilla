#pragma once
#include <timeseries.h>
#include <mutex>
#include <vector>
#include <unordered_map>

class timeseriesmap{

    std::mutex m_rw_mutex;
    std::vector<std::shared_ptr<timeseries>> m_series;
    std::unordered_map<std::string, std::shared_ptr<timeseries>> m_series_map;
};