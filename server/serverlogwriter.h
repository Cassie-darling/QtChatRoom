#ifndef SERVERLOGWRITER_H
#define SERVERLOGWRITER_H

#include <QFile>
#include <QMutex>
#include <QQueue>
#include <QSemaphore>
#include <QString>
#include <QThread>

/**
 * 服务器日志线程（QThread 派生方式）。
 *
 * 采用经典的生产者—消费者模型：
 *   - GUI / 业务线程是生产者，调用 enqueueLine() 把日志压入有界队列
 *   - 本线程是消费者，从队列取日志写入文件，并通过 lineLogged 信号（队列连接）
 *     把日志回传给界面显示
 * 两个信号量：
 *   m_freeSlots  表示队列空闲槽位（初始为容量）
 *   m_usedSlots  表示队列中待写入的条目数（初始为 0）
 * 这样既保证线程安全，也避免队列无限增长导致内存暴涨或界面卡顿。
 */
class ServerLogWriter : public QThread
{
    Q_OBJECT
public:
    explicit ServerLogWriter(QObject *parent = nullptr);
    ~ServerLogWriter() override;

    /** 线程安全：任意线程都可以调用 */
    void enqueueLine(const QString &line);

    /** 写入队列清空后结束线程 */
    void stopAndWait();

    QString logFilePath() const { return m_logFilePath; }

signals:
    /** 日志已落盘，通知界面显示（跨线程自动使用队列连接） */
    void lineLogged(const QString &line);

protected:
    void run() override;

private:
    static constexpr int QueueCapacity = 1024;

    QSemaphore m_freeSlots{QueueCapacity};
    QSemaphore m_usedSlots{0};
    QMutex m_queueMutex;
    QQueue<QString> m_queue;
    QString m_logFilePath;
    bool m_stopping = false;
};

#endif // SERVERLOGWRITER_H
