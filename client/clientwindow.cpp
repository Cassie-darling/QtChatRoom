#include "clientwindow.h"
#include "ui_clientwindow.h"

#include "chatclient.h"
#include "protocol.h"

#include <QColor>
#include <QFont>
#include <QJsonArray>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QThread>
#include <QTime>

ClientWindow::ClientWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::ClientWindow)
{
    ui->setupUi(this);
    applyStyleSheet();

    // ---- 网络对象放到独立线程 ----
    m_thread = new QThread(this);
    m_client = new ChatClient; // 无父对象，随后移入工作线程
    m_client->moveToThread(m_thread);
    connect(m_thread, &QThread::finished, m_client, &QObject::deleteLater);

    connect(m_client, &ChatClient::loginSucceeded, this, &ClientWindow::onLoginSucceeded);
    connect(m_client, &ChatClient::loginRejected, this, &ClientWindow::onLoginRejected);
    connect(m_client, &ChatClient::connectionFailed, this, &ClientWindow::onConnectionFailed);
    connect(m_client, &ChatClient::chatClosed, this, &ClientWindow::onChatClosed);
    connect(m_client, &ChatClient::messageReceived, this, &ClientWindow::onMessageReceived);

    m_thread->start();

    connect(ui->loginButton, &QPushButton::clicked, this, &ClientWindow::onLoginClicked);
    connect(ui->sendButton, &QPushButton::clicked, this, &ClientWindow::onSendClicked);
    connect(ui->messageEdit, &QLineEdit::returnPressed, this, &ClientWindow::onSendClicked);
    connect(ui->nickNameEdit, &QLineEdit::returnPressed, this, &ClientWindow::onLoginClicked);
    connect(ui->quitButton, &QPushButton::clicked, this, &ClientWindow::onQuitClicked);
    connect(ui->userListWidget, &QListWidget::itemDoubleClicked, this,
            &ClientWindow::onUserDoubleClicked);

    ui->stackedWidget->setCurrentWidget(ui->pageLogin);
    ui->statusLabel->setText(QStringLiteral("未连接"));
    ui->nickNameEdit->setFocus();
}

ClientWindow::~ClientWindow()
{
    m_quitting = true;
    if (m_thread->isRunning()) {
        if (m_client) {
            QMetaObject::invokeMethod(
                m_client, [client = m_client]() { client->disconnectFromServer(); },
                Qt::QueuedConnection);
        }
        m_thread->quit();
        m_thread->wait(3000);
    }
    delete ui;
}

void ClientWindow::applyStyleSheet()
{
    setStyleSheet(QStringLiteral(R"(
        QLabel#headerLabel {
            background-color: #00997a;
            color: #ffffff;
            font-size: 20px;
            font-weight: bold;
            padding: 12px 18px;
            border-radius: 6px;
        }
        QFrame#loginCard {
            background-color: #ffffff;
            border: 1px solid #cfd8dc;
            border-radius: 12px;
        }
        QLabel#cardTitle { font-size: 16px; font-weight: bold; color: #00695c; }
        QLabel#loginStatusLabel { color: #b71c1c; }
        QLabel#usersCaption { font-weight: bold; color: #37474f; }
        QLabel#privateLabel { color: #6a1b9a; }
        QLabel#statusLabel { color: #546e7a; }
        QPushButton {
            background-color: #00997a;
            color: #ffffff;
            border: none;
            border-radius: 6px;
            padding: 6px 16px;
            font-weight: bold;
        }
        QPushButton:hover { background-color: #00b18c; }
        QPushButton:disabled { background-color: #b0bec5; color: #eceff1; }
        QLineEdit, QSpinBox, QListWidget {
            border: 1px solid #cfd8dc;
            border-radius: 5px;
            padding: 4px 6px;
            background-color: #ffffff;
        }
        QTextEdit {
            background-color: #ffffff;
            border: 1px solid #cfd8dc;
            border-radius: 6px;
            padding: 6px;
        }
    )"));
}

QString ClientWindow::timeStamp() const
{
    return QTime::currentTime().toString(QStringLiteral("hh:mm:ss"));
}

void ClientWindow::onLoginClicked()
{
    if (m_loggedIn)
        return;

    const QString host = ui->serverIpEdit->text().trimmed();
    const QString nickName = ui->nickNameEdit->text().trimmed();
    const quint16 port = static_cast<quint16>(ui->portSpinBox->value());

    if (host.isEmpty()) {
        ui->loginStatusLabel->setText(QStringLiteral("请输入服务器 IP 地址"));
        ui->serverIpEdit->setFocus();
        return;
    }
    if (nickName.isEmpty()) {
        ui->loginStatusLabel->setText(QStringLiteral("请输入昵称"));
        ui->nickNameEdit->setFocus();
        return;
    }

    m_nickName = nickName;
    m_privateTarget.clear();
    ui->loginButton->setEnabled(false);
    ui->loginStatusLabel->setStyleSheet(QStringLiteral("color: #00695c;"));
    ui->loginStatusLabel->setText(QStringLiteral("正在连接 %1:%2 ...").arg(host).arg(port));

    // 跨线程调用：把连接动作投递到网络线程执行
    QMetaObject::invokeMethod(
        m_client,
        [client = m_client, host, port, nickName]() {
            client->connectToServer(host, port, nickName);
        },
        Qt::QueuedConnection);
}

void ClientWindow::onLoginSucceeded(const QStringList &users)
{
    m_loggedIn = true;
    ui->loginButton->setEnabled(true);
    ui->loginStatusLabel->setStyleSheet(QStringLiteral("color: #b71c1c;"));
    ui->loginStatusLabel->clear();

    ui->chatEdit->clear();
    ui->stackedWidget->setCurrentWidget(ui->pageChat);
    ui->statusLabel->setText(QStringLiteral("已登录：%1  @ %2:%3")
                                 .arg(m_nickName,
                                      ui->serverIpEdit->text().trimmed(),
                                      QString::number(ui->portSpinBox->value())));
    ui->privateLabel->setText(QStringLiteral("私聊对象：无"));

    appendSystemLine(QStringLiteral("已进入聊天室，当前在线 %1 人").arg(users.size()));
    updateUserList(users);
    ui->messageEdit->setFocus();
}

void ClientWindow::onLoginRejected(const QString &reason)
{
    m_loggedIn = false;
    ui->loginButton->setEnabled(true);
    ui->loginStatusLabel->setStyleSheet(QStringLiteral("color: #b71c1c;"));
    ui->loginStatusLabel->setText(QStringLiteral("登录失败：%1").arg(reason));
    ui->nickNameEdit->setFocus();
    ui->nickNameEdit->selectAll();
}

void ClientWindow::onConnectionFailed(const QString &reason)
{
    m_loggedIn = false;
    ui->loginButton->setEnabled(true);
    ui->loginStatusLabel->setStyleSheet(QStringLiteral("color: #b71c1c;"));
    ui->loginStatusLabel->setText(QStringLiteral("连接失败：%1").arg(reason));
    ui->statusLabel->setText(QStringLiteral("未连接"));
    if (!m_quitting) {
        QMessageBox::warning(this, QStringLiteral("连接失败"),
                             QStringLiteral("无法连接到服务器：\n%1\n\n请确认服务器已启动，然后重试。")
                                 .arg(reason));
    }
}

void ClientWindow::onChatClosed(const QString &reason)
{
    if (!m_loggedIn)
        return;

    appendErrorLine(QStringLiteral("连接已断开：%1").arg(reason));
    m_loggedIn = false;
    ui->statusLabel->setText(QStringLiteral("未连接"));
    updateUserList({});

    if (!m_quitting) {
        QMessageBox::information(this, QStringLiteral("连接已断开"),
                                 QStringLiteral("与服务器的连接已断开：\n%1\n\n将返回登录界面。")
                                     .arg(reason));
    }
    backToLoginPage();
}

void ClientWindow::backToLoginPage()
{
    ui->loginButton->setEnabled(true);
    ui->loginStatusLabel->clear();
    ui->privateLabel->setText(QStringLiteral("私聊对象：无"));
    m_privateTarget.clear();
    ui->stackedWidget->setCurrentWidget(ui->pageLogin);
    ui->nickNameEdit->setFocus();
}

void ClientWindow::onSendClicked()
{
    if (!m_loggedIn)
        return;

    const QString text = ui->messageEdit->text().trimmed();
    if (text.isEmpty())
        return;

    if (m_privateTarget.isEmpty()) {
        QMetaObject::invokeMethod(
            m_client, [client = m_client, text]() { client->sendChatMessage(text); },
            Qt::QueuedConnection);
    } else {
        const QString target = m_privateTarget;
        QMetaObject::invokeMethod(
            m_client,
            [client = m_client, target, text]() { client->sendPrivateMessage(target, text); },
            Qt::QueuedConnection);
    }

    ui->messageEdit->clear();
    ui->messageEdit->setFocus();
}

void ClientWindow::onQuitClicked()
{
    m_quitting = true;
    if (m_loggedIn) {
        QMetaObject::invokeMethod(
            m_client, [client = m_client]() { client->disconnectFromServer(); },
            Qt::QueuedConnection);
    }
    close();
}

void ClientWindow::onMessageReceived(const QJsonObject &object)
{
    const Protocol::Type type =
        Protocol::typeFromString(object.value(QStringLiteral("type")).toString());

    switch (type) {
    case Protocol::Type::Message:
        appendChatLine(object.value(QStringLiteral("sender")).toString(),
                       object.value(QStringLiteral("text")).toString());
        break;
    case Protocol::Type::Private:
        appendPrivateLine(object.value(QStringLiteral("sender")).toString(),
                          object.value(QStringLiteral("target")).toString(),
                          object.value(QStringLiteral("text")).toString());
        break;
    case Protocol::Type::NewUser:
    case Protocol::Type::UserLeft:
        // 加入/离开提示由服务器下发的 system 消息统一显示，
        // 这里只依赖随后的 userlist 消息刷新列表，避免同一条事件提示两次。
        break;
    case Protocol::Type::UserList: {
        QStringList users;
        const QJsonArray array = object.value(QStringLiteral("userlist")).toArray();
        for (const QJsonValue &value : array)
            users << value.toString();
        updateUserList(users);
        break;
    }
    case Protocol::Type::PrivateFailed:
        appendErrorLine(QStringLiteral("私聊失败：%1")
                            .arg(object.value(QStringLiteral("reason")).toString()));
        break;
    case Protocol::Type::System:
        appendSystemLine(object.value(QStringLiteral("text")).toString());
        break;
    default:
        break;
    }
}

void ClientWindow::updateUserList(const QStringList &users)
{
    ui->userListWidget->clear();

    for (const QString &name : users) {
        auto *item = new QListWidgetItem(name, ui->userListWidget);
        if (name == m_nickName) {
            QFont font = item->font();
            font.setBold(true);
            item->setFont(font);
            item->setForeground(QColor(QStringLiteral("#00997a")));
            item->setToolTip(QStringLiteral("这是你自己"));
        }
    }

    // 私聊对象已离线时自动取消私聊状态
    if (!m_privateTarget.isEmpty() && !users.contains(m_privateTarget)) {
        m_privateTarget.clear();
        ui->privateLabel->setText(QStringLiteral("私聊对象：无"));
    }

    ui->usersCaption->setText(QStringLiteral("在线用户（%1）").arg(users.size()));
}

void ClientWindow::onUserDoubleClicked(QListWidgetItem *item)
{
    if (!item || !m_loggedIn)
        return;

    const QString name = item->text();
    if (name == m_nickName) {
        m_privateTarget.clear();
        ui->privateLabel->setText(QStringLiteral("私聊对象：无"));
        return;
    }

    if (m_privateTarget == name) {
        m_privateTarget.clear();
        ui->privateLabel->setText(QStringLiteral("私聊对象：无"));
    } else {
        m_privateTarget = name;
        ui->privateLabel->setText(QStringLiteral("私聊对象：%1").arg(name));
    }
    ui->messageEdit->setFocus();
}

void ClientWindow::appendSystemLine(const QString &text)
{
    ui->chatEdit->append(QStringLiteral("<span style='color:#78909c;'>[%1] %2</span>")
                             .arg(timeStamp(), text.toHtmlEscaped()));
}

void ClientWindow::appendChatLine(const QString &sender, const QString &text)
{
    const QString prefix = (sender == m_nickName) ? QStringLiteral("%1（我）").arg(sender) : sender;
    ui->chatEdit->append(
        QStringLiteral("<span style='color:#9e9e9e;'>[%1]</span> "
                       "<b style='color:#00796b;'>%2：</b>%3")
            .arg(timeStamp(), prefix.toHtmlEscaped(), text.toHtmlEscaped()));
}

void ClientWindow::appendPrivateLine(const QString &sender, const QString &target,
                                     const QString &text)
{
    QString head;
    if (sender == m_nickName)
        head = QStringLiteral("[私聊] 我 → %1").arg(target);
    else
        head = QStringLiteral("[私聊] %1 → 我").arg(sender);

    ui->chatEdit->append(
        QStringLiteral("<span style='color:#9e9e9e;'>[%1]</span> "
                       "<b style='color:#6a1b9a;'>%2：</b><span style='color:#6a1b9a;'>%3</span>")
            .arg(timeStamp(), head.toHtmlEscaped(), text.toHtmlEscaped()));
}

void ClientWindow::appendErrorLine(const QString &text)
{
    ui->chatEdit->append(
        QStringLiteral("<span style='color:#c62828;'>[%1] %2</span>")
            .arg(timeStamp(), text.toHtmlEscaped()));
}
