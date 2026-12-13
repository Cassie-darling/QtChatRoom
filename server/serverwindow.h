#ifndef SERVERWINDOW_H
#define SERVERWINDOW_H

#include <QMainWindow>
#include <QStringList>

QT_BEGIN_NAMESPACE
namespace Ui {
class ServerWindow;
}
QT_END_NAMESPACE

class ChatServer;
class ServerLogWriter;

/**
 * 服务器界面（主线程）。
 * 负责：启停服务器、显示运行状态与在线人数、显示服务器日志。
 * 所有网络与业务逻辑在 ChatServer 中完成，界面只做展示。
 */
class ServerWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit ServerWindow(QWidget *parent = nullptr);
    ~ServerWindow() override;

private slots:
    void onStartClicked();
    void onStopClicked();
    void onOnlineChanged(int count, const QStringList &users);
    void onServerLog(const QString &line);
    void appendLogToUi(const QString &line);

private:
    void appendLog(const QString &line);
    void updateRunningState(bool running);
    void applyStyleSheet();

    Ui::ServerWindow *ui = nullptr;
    ChatServer *m_server = nullptr;
    ServerLogWriter *m_logWriter = nullptr;
};

#endif // SERVERWINDOW_H
