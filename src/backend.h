#pragma once

#include <QObject>
#include <QProcess>
#include <QQueue>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

// The kanabun board. Reads it with `kanabun ls --all --json` and changes it
// with `kanabun add`, `update` and `rm`; kanabun stays the only owner of the
// data. Tests pass a fake kanabun.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList columns READ columns NOTIFY boardChanged)
    Q_PROPERTY(QStringList projects READ projects NOTIFY boardChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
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
    void boardChanged();
    void errorChanged();

private:
    void change(const QStringList &arguments);
    void next();
    void setError(const QString &error);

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
