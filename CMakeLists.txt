cmake_minimum_required(VERSION 3.16)

project(QtChatRoom VERSION 1.0.0 LANGUAGES CXX)

# ---------------------------------------------------------------------------
# 实验四：基于多线程技术的多用户聊天室
# 目录结构（subdirs 工程）：
#   common/  通信协议（JSON 编解码），服务器与客户端共用
#   server/  聊天室服务器（QTcpServer + 线程池 + 日志线程）
#   client/  聊天室客户端（QTcpSocket 位于工作线程）
# ---------------------------------------------------------------------------

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets Network)

add_subdirectory(common)
add_subdirectory(server)
add_subdirectory(client)

# 将可执行文件统一输出到 bin 目录，便于打包与运行
set_target_properties(chatroom_server chatroom_client PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
