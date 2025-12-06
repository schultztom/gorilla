# Create a static library from the source files
ADD_LIBRARY(gorilla STATIC)
TARGET_INCLUDE_DIRECTORIES(gorilla PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../include)
TARGET_SOURCES(gorilla PRIVATE 
    shardmap.cpp
    timeseries.cpp
    compressed_block_reader.cpp
)