ADD_EXECUTABLE(gorilla_tests "")

TARGET_INCLUDE_DIRECTORIES(gorilla_tests PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../include)
TARGET_SOURCES(gorilla_tests PRIVATE testmain.cpp)