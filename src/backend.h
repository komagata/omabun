#pragma once

#include <QLocale>
#include <QObject>
#include <QJsonObject>
#include <QProcess>
#include <QQueue>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

// The kanabun board. Reads it with `kanabun ls --all --json` and changes it
// with `kanabun add`, `update` and `rm`; kanabun stays the only owner of the
// data. Replies use its show, answer and note commands. Tests pass a fake kanabun.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList columns READ columns NOTIFY boardChanged)
    Q_PROPERTY(QStringList projects READ projects NOTIFY boardChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

    Q_PROPERTY(QVariantMap replyTarget READ replyTarget NOTIFY replyChanged)
    Q_PROPERTY(bool replyBusy READ replyBusy NOTIFY replyChanged)
    Q_PROPERTY(bool replyReady READ replyReady NOTIFY replyChanged)
    Q_PROPERTY(QString replyError READ replyError NOTIFY replyChanged)

    Q_PROPERTY(QVariantMap detailTask READ detailTask NOTIFY detailChanged)
    Q_PROPERTY(bool detailBusy READ detailBusy NOTIFY detailChanged)
    Q_PROPERTY(QString detailError READ detailError NOTIFY detailChanged)

public:
    QVariantMap replyTarget() const { return m_replyTarget; }
    bool replyBusy() const { return m_replyBusy; }
    bool replyReady() const { return m_replyReady; }
    QString replyError() const { return m_replyError; }
    QVariantMap detailTask() const { return m_detailTask; }
    bool detailBusy() const { return m_detailBusy; }
    QString detailError() const { return m_detailError; }
    // A kanabun timestamp (UTC, ISO 8601) as local time in the locale's short
    // form; anything else is returned as it is.
    static QString localTime(const QString &timestamp, const QLocale &locale);
    Q_INVOKABLE QString formatTime(const QString &timestamp) const { return localTime(timestamp, QLocale()); }
    Q_INVOKABLE void openDetails(int id);
    Q_INVOKABLE void closeDetails();
    Q_INVOKABLE void reloadDetails();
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
    void detailChanged();
    void boardChanged();
    void errorChanged();

private:
    void change(const QStringList &arguments);
    void next();
    void setError(const QString &error);

    enum class ReplyPhase { Idle, Load, Check, Write };
    void startReply(bool sending);
    void runReply();
    void finishReply(int exitCode);
    void failReply(const QString &message);
    void stopReply();
    QProcess m_replyProcess;
    QTimer m_replyTimeout;
    QByteArray m_replyBuffer;
    QVariantMap m_replyTarget;
    QString m_replyError, m_replyText;
    bool m_replyBusy = false, m_replyReady = false;
    int m_replyId = 0;
    ReplyPhase m_replyPhase = ReplyPhase::Idle;

    void startDetails(int id);
    void stopDetails();
    void failDetails(const QString &message);
    void finishDetails(int exitCode, QProcess::ExitStatus exitStatus);
    QProcess m_detailProcess;
    QTimer m_detailTimeout;
    QByteArray m_detailBuffer;
    QVariantMap m_detailTask;
    QString m_detailError;
    int m_detailId = 0;
    bool m_detailBusy = false;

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
