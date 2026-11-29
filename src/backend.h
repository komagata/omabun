#pragma once

#include <QObject>
#include <QJsonObject>
#include <QProcess>
#include <QQueue>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

// The kanabun board. Reads it with `kanabun ls --all --json` and changes it
// with `kanabun add`, `update` and `rm`; kanabun stays the only owner of the
// data. Replies use its intake MCP tools. Tests pass a fake kanabun.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList columns READ columns NOTIFY boardChanged)
    Q_PROPERTY(QStringList projects READ projects NOTIFY boardChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

    Q_PROPERTY(QVariantMap replyTarget READ replyTarget NOTIFY replyChanged)
    Q_PROPERTY(bool replyBusy READ replyBusy NOTIFY replyChanged)
    Q_PROPERTY(bool replyReady READ replyReady NOTIFY replyChanged)
    Q_PROPERTY(QString replyError READ replyError NOTIFY replyChanged)

public:
    QVariantMap replyTarget() const { return m_replyTarget; }
    bool replyBusy() const { return m_replyBusy; }
    bool replyReady() const { return m_replyReady; }
    QString replyError() const { return m_replyError; }
    Q_INVOKABLE void openReply(int id);
    Q_INVOKABLE void sendReply(const QString &text);
    Q_INVOKABLE void closeReply();
    explicit Backend(const QString &kanabun = {}, QObject *parent = nullptr);
    ~Backend() override;

    QVariantList columns() const { return m_columns; }
    QStringList projects() const { return m_projects; }
    QString error() const { return m_error; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void add(const QString &title, const QString &project);
    Q_INVOKABLE void update(int id, const QString &title, const QString &project);
    Q_INVOKABLE void setStatus(int id, const QString &status);
    Q_INVOKABLE void remove(int id);

    // One entry per status, in board order, each with its tasks newest first.
    static QVariantList parseBoard(const QByteArray &json, bool *ok = nullptr);
    static QStringList statuses();

signals:
    void replyChanged();
    void replySent(int id);
    void boardChanged();
    void errorChanged();

private:
    void change(const QStringList &arguments);
    void next();
    void setError(const QString &error);

    enum class ReplyPhase { Idle, Initialize, Load, Check, Write };
    void startReply(bool sending);
    void replyRequest(const QString &method, const QJsonObject &params);
    void replyTool(const QString &name, const QJsonObject &args);
    void readReply();
    void failReply(const QString &message);
    void stopReply();
    QProcess m_replyProcess;
    QTimer m_replyTimeout;
    QByteArray m_replyBuffer;
    QVariantMap m_replyTarget;
    QString m_replyError, m_replyText;
    bool m_replyBusy = false, m_replyReady = false, m_replySending = false;
    int m_replyId = 0, m_rpcId = 0;
    ReplyPhase m_replyPhase = ReplyPhase::Idle;

    QString m_kanabun;
    QVariantList m_columns;
    QStringList m_projects;
    QString m_error;
    QByteArray m_lastJson;
    QProcess m_process;
    QQueue<QStringList> m_queue;
    bool m_listing = false;
    bool m_refreshWanted = false;
    bool m_errorFromListing = false;
    QTimer m_poll;
};
