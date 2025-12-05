#pragma once
#include <mutex>

class timeseries{

    std::mutex m_data_mutex;
};