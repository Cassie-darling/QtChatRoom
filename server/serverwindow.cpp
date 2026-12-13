#include "serverwindow.h"
#include "ui_serverwindow.h"

#include "chatserver.h"
#include "serverlogwriter.h"

#include <QDateTime>
#include <QMessageBox>
#include <QTime>

ServerWindow::ServerWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::ServerWindow)
{
    ui->setupUi(this);
    applyStyleSheet();

    m_server = new ChatServer(this);
    m_logWriter = new ServerLogWriter(this);

    // 日志线程通过队列连接把日志回传给界面线程，界面不会被写文件阻塞
    connect(m_logWriter, &ServerLogWriter::lineLogged, this, &ServerWindow::appendLogToUi);
    connect(m_server, &ChatServer::logMessage, this, &ServerWindow::onServerLog);
    connect(m_server, &ChatServer::onlineChanged, this, &ServerWindow::onOnlineChanged);

    connect(ui->startButton, &QPushButton::clicked, this, &ServerWindow::onStartClicked);
    connect(ui->stopButton, &QPushButton::clicked, this, &ServerWindow::onStopClicked);

    m_logWriter->start();
    appendLog(QStringLiteral("[服务器] 程序启动，请点击“启动服务器”开始监听"));
    updateRunningState(false);
}

ServerWindow::~ServerWindow()
{
    m_server->stopServer();
    m_logWriter->stopAndWait();
    delete ui;
}

void ServerWindow::applyStyleSheet()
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
        QLabel#statusLabel { font-weight: bold; color: #b71c1c; }
        QLabel#logCaption { font-weight: bold; color: #37474f; }
        QLabel#onlineLabel { color: #00695c; font-weight: bold; }
        QLabel#hintLabel { color: #78909c; }
        QPushButton {
            background-color: #00997a;
            color: #ffffff;
            border: none;
            border-radius: 6px;
            padding: 6px 18px;
            font-weight: bold;
        }
        QPushButton:hover { background-color: #00b18c; }
        QPushButton:disabled { background-color: #b0bec5; color: #eceff1; }
        QPlainTextEdit {
            background-color: #ffffff;
            border: 1px solid #cfd8dc;
            border-radius: 6px;
            padding: 6px;
            font-family: "Consolas", "Microsoft YaHei";
            font-size: 12px;
        }
        QSpinBox {
            border: 1px solid #cfd8dc;
            border-radius: 5px;
            padding: 3px 6px;
            min-width: 70px;
        }
    )"));
}

void ServerWindow::appendLog(const QString &line)
{
    // 交给日志线程写文件，写完后由线程把日志推回界面显示
    m_logWriter->enqueueLine(QStringLiteral("[%1] %2")
                                 .arg(QTime::currentTime().toString(QStringLiteral("hh:mm:ss")), line));
}

void ServerWindow::appendLogToUi(const QString &line)
{
    ui->logEdit->appendPlainText(line);
}

void ServerWindow::onServerLog(const QString &line)
{
    appendLog(line);
}

void ServerWindow::onStartClicked()
{
    const quint16 port = static_cast<quint16>(ui->portSpinBox->value());
    if (!m_server->startServer(port)) {
        QMessageBox::warning(this, QStringLiteral("启动失败"),
                             QStringLiteral("端口 %1 启动失败：%2\n请更换端口后重试。")
                                 .arg(port)
                                 .arg(m_server->errorString()));
        updateRunningState(false);
        return;
    }
    updateRunningState(true);
}

void ServerWindow::onStopClicked()
{
    m_server->stopServer();
    updateRunningState(false);
}

void ServerWindow::updateRunningState(bool running)
{
    ui->startButton->setEnabled(!running);
    ui->stopButton->setEnabled(running);
    ui->portSpinBox->setEnabled(!running);

    if (running) {
        ui->statusLabel->setText(QStringLiteral("服务器状态：监听中  0.0.0.0:%1")
                                     .arg(m_server->serverPort()));
        ui->statusLabel->setStyleSheet(QStringLiteral("font-weight: bold; color: #00695c;"));
    } else {
        ui->statusLabel->setText(QStringLiteral("服务器状态：未启动"));
        ui->statusLabel->setStyleSheet(QStringLiteral("font-weight: bold; color: #b71c1c;"));
    }
}

void ServerWindow::onOnlineChanged(int count, const QStringList &users)
{
    if (users.isEmpty()) {
        ui->onlineLabel->setText(QStringLiteral("在线用户：%1 人").arg(count));
    } else {
        ui->onlineLabel->setText(
            QStringLiteral("在线用户：%1 人（%2）").arg(count).arg(users.join(QStringLiteral("、"))));
    }
}
