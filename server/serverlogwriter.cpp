#include "serverlogwriter.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QMutexLocker>

ServerLogWriter::ServerLogWriter(QObject *parent)
    : QThread(parent)
    , m_logFilePath(QStringLiteral("%1/logs/server_%2.log")
                        .arg(QCoreApplication::applicationDirPath(),
                             QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_hhmmss"))))
{
}

ServerLogWriter::~ServerLogWriter()
{
    stopAndWait();
}

void ServerLogWriter::enqueueLine(const QString &line)
{
    {
        QMutexLocker locker(&m_queueMutex);
        if (m_stopping)
            return;
    }

    // 队列已满时最多等待 50ms，仍然入队失败就丢弃该条日志，
    // 保证业务线程（主线程）绝不会因为写日志而长时间阻塞。
    if (!m_freeSlots.tryAcquire(1, 50))
        return;

    {
        QMutexLocker locker(&m_queueMutex);
        m_queue.enqueue(line);
    }
    m_usedSlots.release(1);
}

void ServerLogWriter::stopAndWait()
{
    {
        QMutexLocker locker(&m_queueMutex);
        if (m_stopping)
            return;
        m_stopping = true;
    }
    // 唤醒可能在 m_usedSlots.acquire() 上等待的消费线程
    m_usedSlots.release(1);
    wait();
}

void ServerLogWriter::run()
{
    QDir().mkpath(QFileInfo(m_logFilePath).absolutePath());
    QFile file(m_logFilePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        // 文件打不开也不能让线程死掉，退化为仅界面显示
        m_logFilePath.clear();
    }

    for (;;) {
        m_usedSlots.acquire();

        QString line;
        bool hasLine = false;
        {
            QMutexLocker locker(&m_queueMutex);
            if (!m_queue.isEmpty()) {
                line = m_queue.dequeue();
                hasLine = true;
            }
        }

        if (hasLine) {
            if (file.isOpen()) {
                file.write(line.toUtf8());
                file.write("\n");
                file.flush();
            }
            m_freeSlots.release(1);
            emit lineLogged(line);
            continue;
        }

        // 队列为空且已请求停止 -> 退出线程
        {
            QMutexLocker locker(&m_queueMutex);
            if (m_stopping && m_queue.isEmpty())
                break;
        }
    }

    if (file.isOpen())
        file.close();
}
