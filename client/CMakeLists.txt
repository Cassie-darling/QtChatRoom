add_executable(chatroom_client WIN32
    main.cpp
    clientwindow.h
    clientwindow.cpp
    clientwindow.ui
    chatclient.h
    chatclient.cpp
)

target_link_libraries(chatroom_client PRIVATE
    chatcommon
    Qt6::Widgets
    Qt6::Network
)
