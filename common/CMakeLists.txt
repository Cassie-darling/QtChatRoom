add_library(chatcommon STATIC
    protocol.h
    protocol.cpp
)

target_include_directories(chatcommon PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(chatcommon PUBLIC Qt6::Core)
