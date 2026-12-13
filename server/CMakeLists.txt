add_executable(chatroom_server WIN32
    main.cpp
    serverwindow.h
    serverwindow.cpp
    serverwindow.ui
    chatserver.h
    chatserver.cpp
    clientsession.h
    clientsession.cpp
    messagetask.h
    messagetask.cpp
    serverlogwriter.h
    serverlogwriter.cpp
)

target_link_libraries(chatroom_server PRIVATE
    chatcommon
    Qt6::Widgets
    Qt6::Network
)
