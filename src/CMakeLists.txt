ADD_LIBRARY(gorilla SHARED)
TARGET_INCLUDE_DIRECTORIES(gorilla PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../include)
TARGET_SOURCES(gorilla PRIVATE
    shardmap.cpp
    timeseries.cpp
)