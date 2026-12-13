#include "serverwindow.h"

#include <QApplication>
#include <QFont>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("QtChatRoomServer"));
    app.setApplicationVersion(QStringLiteral("1.0.0"));
    QApplication::setFont(QFont(QStringLiteral("Microsoft YaHei UI"), 10));

    ServerWindow window;
    window.show();

    return app.exec();
}
