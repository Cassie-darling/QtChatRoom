#include "clientwindow.h"

#include <QApplication>
#include <QFont>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("QtChatRoomClient"));
    app.setApplicationVersion(QStringLiteral("1.0.0"));
    QApplication::setFont(QFont(QStringLiteral("Microsoft YaHei UI"), 10));

    ClientWindow window;
    window.show();

    return app.exec();
}
