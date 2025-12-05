#pragma once
#include <timeseriesmap.h>

class shardmap{

    std::vector<std::unique_ptr<timeseriesmap>> m_shards;
};