#ifndef CLIENTWINDOW_H
#define CLIENTWINDOW_H

#include <QJsonObject>
#include <QMainWindow>
#include <QStringList>

QT_BEGIN_NAMESPACE
namespace Ui {
class ClientWindow;
}
QT_END_NAMESPACE

class ChatClient;
class QListWidgetItem;
class QThread;

/**
 * 客户端界面（主线程）。
 *
 * ChatClient（含 QTcpSocket）被 moveToThread 到一个独立工作线程，
 * 界面通过信号槽接收网络事件，因此网络卡顿不会阻塞界面。
 */
class ClientWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit ClientWindow(QWidget *parent = nullptr);
    ~ClientWindow() override;

private slots:
    void onLoginClicked();
    void onSendClicked();
    void onQuitClicked();

    void onLoginSucceeded(const QStringList &users);
    void onLoginRejected(const QString &reason);
    void onConnectionFailed(const QString &reason);
    void onChatClosed(const QString &reason);
    void onMessageReceived(const QJsonObject &object);
    void onUserDoubleClicked(QListWidgetItem *item);

private:
    void applyStyleSheet();
    void updateUserList(const QStringList &users);
    void appendSystemLine(const QString &text);
    void appendChatLine(const QString &sender, const QString &text);
    void appendPrivateLine(const QString &sender, const QString &target, const QString &text);
    void appendErrorLine(const QString &text);
    void backToLoginPage();
    QString timeStamp() const;

    Ui::ClientWindow *ui = nullptr;
    QThread *m_thread = nullptr;
    ChatClient *m_client = nullptr;

    QString m_nickName;
    QString m_privateTarget;
    bool m_loggedIn = false;
    bool m_quitting = false;
};

#endif // CLIENTWINDOW_H
