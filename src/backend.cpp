#include "backend.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QStandardPaths>
#include <algorithm>

namespace {
// kanabun keeps every finished task forever; the board shows the latest.
const int kMaxDone = 50;

QString oneLine(const QJsonValue &value) {
    return value.toString().simplified();
}
}

QStringList Backend::statuses() {
    return {"todo", "doing", "needs_human", "done"};
}

Backend::Backend(const QString &kanabun, QObject *parent) : QObject(parent), m_kanabun(kanabun) {
    // A launcher-started app does not have ~/.local/bin on its PATH.
    if (m_kanabun.isEmpty())
        m_kanabun = QStandardPaths::findExecutable("kanabun");
    if (m_kanabun.isEmpty())
        m_kanabun = QStandardPaths::findExecutable("kanabun", {QDir::homePath() + "/.local/bin"});

    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        setError(tr("Could not run kanabun."));
        m_listing = false;
        m_queue.clear();
    });
    connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        const QByteArray out = m_process.readAllStandardOutput();
        const QString err = QString::fromUtf8(m_process.readAllStandardError()).simplified().left(300);
        if (code != 0) {
            setError(err.isEmpty() ? tr("kanabun failed.") : err);
            m_errorFromListing = m_listing;
        } else if (m_listing) {
            // A failed change stays on screen until the next change; only a
            // failed read is cleared by a read that works.
            if (m_errorFromListing)
                setError({});
            if (out != m_lastJson) {
                bool ok = false;
                const QVariantList columns = parseBoard(out, &ok);
                if (ok) {
                    m_lastJson = out;
                    m_columns = columns;
                    QSet<QString> seen;
                    m_projects.clear();
                    for (const auto &column : columns)
                        for (const auto &task : column.toMap().value("tasks").toList()) {
                            const QString project = task.toMap().value("project").toString();
                            if (!project.isEmpty() && !seen.contains(project)) {
                                seen.insert(project);
                                m_projects.append(project);
                            }
                        }
                    m_projects.sort(Qt::CaseInsensitive);
                    emit boardChanged();
                }
            }
        }
        // Every change is followed by a fresh read, so the board shows what
        // kanabun now holds rather than what the app expected.
        if (!m_listing)
            m_refreshWanted = true;
        m_listing = false;
        next();
    });

    if (m_kanabun.isEmpty()) {
        setError(tr("kanabun is not installed."));
        return;
    }
    m_poll.setInterval(3000);
    connect(&m_poll, &QTimer::timeout, this, &Backend::refresh);
    m_poll.start();
    refresh();
}

Backend::~Backend() {
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished(1000);
    }
}

QVariantList Backend::parseBoard(const QByteArray &json, bool *ok) {
    const QJsonDocument document = QJsonDocument::fromJson(json);
    if (ok)
        *ok = document.isArray();

    QHash<QString, QVariantList> byStatus;
    QJsonArray tasks = document.array();
    for (const auto &value : tasks) {
        const QJsonObject task = value.toObject();
        const int id = task.value("id").toInt();
        const QString status = task.value("status").toString();
        if (id <= 0 || !statuses().contains(status))
            continue;
        byStatus[status].append(QVariantMap{
            {"id", id},
            {"title", oneLine(task.value("title"))},
            {"project", oneLine(task.value("project"))},
            {"status", status},
            {"assignee", oneLine(task.value("assignee"))},
            {"question", oneLine(task.value("question")).left(400)},
            {"stalled", task.value("stalled").toBool()},
        });
    }

    QVariantList columns;
    for (const auto &status : statuses()) {
        QVariantList list = byStatus.value(status);
        // Newest first: kanabun numbers tasks in the order they were added.
        std::sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) {
            return a.toMap().value("id").toInt() > b.toMap().value("id").toInt();
        });
        const int total = list.size();
        if (status == "done" && list.size() > kMaxDone)
            list = list.mid(0, kMaxDone);
        columns.append(QVariantMap{{"status", status}, {"tasks", list}, {"total", total}});
    }
    return columns;
}

void Backend::refresh() {
    m_refreshWanted = true;
    next();
}

void Backend::add(const QString &title, const QString &project) {
    if (title.trimmed().isEmpty() || project.trimmed().isEmpty())
        return;
    change({"add", "--project", project.trimmed(), "--", title.trimmed()});
}

void Backend::update(int id, const QString &title, const QString &project) {
    if (id <= 0 || title.trimmed().isEmpty() || project.trimmed().isEmpty())
        return;
    change({"update", QString::number(id), "--title", title.trimmed(), "--project", project.trimmed()});
}

void Backend::setStatus(int id, const QString &status) {
    if (id <= 0 || !statuses().contains(status))
        return;
    change({"update", QString::number(id), "--status", status});
}

void Backend::remove(int id) {
    if (id > 0)
        change({"rm", QString::number(id)});
}

void Backend::change(const QStringList &arguments) {
    if (m_kanabun.isEmpty())
        return;
    setError({});
    m_queue.enqueue(arguments);
    next();
}

void Backend::next() {
    if (m_kanabun.isEmpty() || m_process.state() != QProcess::NotRunning)
        return;
    if (!m_queue.isEmpty()) {
        m_listing = false;
        m_process.start(m_kanabun, m_queue.dequeue());
    } else if (m_refreshWanted) {
        m_refreshWanted = false;
        m_listing = true;
        m_process.start(m_kanabun, {"ls", "--all", "--json"});
    }
}

void Backend::setError(const QString &error) {
    if (error == m_error)
        return;
    m_error = error;
    emit errorChanged();
}
