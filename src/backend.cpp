#include "backend.h"

#include <QDateTime>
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
    m_detailTimeout.setSingleShot(true);
    m_detailTimeout.setInterval(10000);
    connect(&m_detailTimeout, &QTimer::timeout, this, [this] {
        failDetails(tr("Task details timed out."));
    });
    connect(&m_detailProcess, &QProcess::readyReadStandardOutput, this, [this] {
        m_detailBuffer += m_detailProcess.readAllStandardOutput();
        if (m_detailBuffer.size() > 4 * 1024 * 1024)
            failDetails(tr("Invalid task details from kanabun."));
    });
    connect(&m_detailProcess, &QProcess::readyReadStandardError, this, [this] {
        // Drain without retaining unbounded or potentially sensitive diagnostics.
        m_detailProcess.readAllStandardError();
    });
    connect(&m_detailProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (m_detailBusy && error == QProcess::FailedToStart)
            failDetails(tr("Could not run kanabun."));
    });
    connect(&m_detailProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (m_detailBusy)
            finishDetails(code, status);
    });
    m_replyTimeout.setSingleShot(true);
    m_replyTimeout.setInterval(10000);
    connect(&m_replyTimeout, &QTimer::timeout, this, [this] {
        failReply(tr("Reply timed out. Delivery may be uncertain; check the task before retrying."));
    });
    connect(&m_replyProcess, &QProcess::readyReadStandardOutput, this, [this] {
        m_replyBuffer += m_replyProcess.readAllStandardOutput();
        if (m_replyBusy && m_replyBuffer.size() > 4 * 1024 * 1024)
            failReply(tr("Invalid reply from kanabun."));
    });
    connect(&m_replyProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (!m_replyBusy)
            return;
        if (error == QProcess::FailedToStart)
            failReply(tr("Could not run reply service. Check the task before retrying."));
        else
            failReply(tr("Reply service stopped. Delivery may be uncertain; check the task before retrying."));
    });
    connect(&m_replyProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (m_replyBusy && status == QProcess::NormalExit)
            finishReply(code);
    });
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
        next();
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
    stopDetails();
    disconnect(&m_replyProcess, nullptr, this, nullptr);
    m_replyProcess.kill();
    m_replyProcess.waitForFinished(1000);
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished(1000);
    }
}

QString Backend::localTime(const QString &timestamp, const QLocale &locale) {
    if (!timestamp.contains('T')) {
        const QDate date = QDate::fromString(timestamp, Qt::ISODate);
        return date.isValid() ? locale.toString(date, QLocale::ShortFormat) : timestamp;
    }
    const QDateTime time = QDateTime::fromString(timestamp, Qt::ISODateWithMs);
    return time.isValid() ? locale.toString(time.toLocalTime(), QLocale::ShortFormat) : timestamp;
}

void Backend::openDetails(int id) {
    if (id <= 0)
        return;
    startDetails(id);
}

void Backend::reloadDetails() {
    if (m_detailId > 0 && !m_detailBusy)
        startDetails(m_detailId);
}

void Backend::closeDetails() {
    stopDetails();
    m_detailId = 0;
    m_detailTask.clear();
    m_detailError.clear();
    emit detailChanged();
}

void Backend::startDetails(int id) {
    stopDetails();
    m_detailId = id;
    m_detailTask.clear();
    m_detailError.clear();
    m_detailBusy = true;
    m_detailBuffer.clear();
    emit detailChanged();
    if (m_kanabun.isEmpty()) {
        failDetails(tr("kanabun is not installed."));
        return;
    }
    m_detailTimeout.start();
    m_detailProcess.start(m_kanabun, {"show", QString::number(id), "--json"});
}

void Backend::stopDetails() {
    m_detailTimeout.stop();
    m_detailBusy = false;
    m_detailBuffer.clear();
    if (m_detailProcess.state() != QProcess::NotRunning) {
        m_detailProcess.kill();
        m_detailProcess.waitForFinished(1000);
    }
}

void Backend::failDetails(const QString &message) {
    stopDetails();
    m_detailTask.clear();
    m_detailError = message;
    emit detailChanged();
}

void Backend::finishDetails(int exitCode, QProcess::ExitStatus exitStatus) {
    const int requestedId = m_detailId;
    const QByteArray output = m_detailBuffer;
    const QString errorOutput = QString::fromUtf8(m_detailProcess.readAllStandardError()).simplified().left(300);
    m_detailTimeout.stop();
    m_detailBusy = false;
    if (exitStatus != QProcess::NormalExit || exitCode != 0) {
        m_detailError = errorOutput.isEmpty() ? tr("kanabun failed.") : errorOutput;
    } else {
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(output, &parseError);
        const QJsonObject task = doc.object();
        bool valid = parseError.error == QJsonParseError::NoError && doc.isObject()
            && task.value("id").isDouble() && task.value("id").toInt() == requestedId
            && task.value("title").isString() && task.value("status").isString()
            && statuses().contains(task.value("status").toString());
        for (const QString field : {"project", "assignee", "body", "question", "result"})
            valid = valid && (task.value(field).isUndefined() || task.value(field).isNull() || task.value(field).isString());
        const QJsonValue notesValue = task.value("notes");
        valid = valid && (notesValue.isUndefined() || notesValue.isNull() || notesValue.isArray());
        QVariantList notes;
        for (const QJsonValue &noteValue : notesValue.toArray()) {
            const QJsonObject note = noteValue.toObject();
            const auto author = note.value("author"), createdAt = note.value("created_at"), body = note.value("body");
            if (!noteValue.isObject() || !note.contains("author") || !note.contains("created_at") || !note.contains("body")
                || !(author.isNull() || author.isString())
                || !(createdAt.isNull() || createdAt.isString())
                || !(body.isNull() || body.isString())) {
                valid = false;
                break;
            }
            notes.append(QVariantMap{{"author", author.toString()}, {"created_at", createdAt.toString()}, {"body", body.toString()},
                                     {"answer", note.value("answer_to").isString()}});
        }
        if (!valid) {
            m_detailError = tr("Invalid task details from kanabun.");
        } else {
            m_detailTask = task.toVariantMap();
            m_detailTask.remove("question_token");
            m_detailTask.remove("notes");
            m_detailTask.insert("notes", notes);
            for (const QString field : {"project", "assignee", "body", "question", "result"})
                if (m_detailTask.value(field).isNull()) m_detailTask.insert(field, QString());
            m_detailError.clear();
        }
    }
    emit detailChanged();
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
    if (m_replyBusy) {
        if (m_replyProcess.state() == QProcess::NotRunning)
            runReply();
        return;
    }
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

// Reply sessions have an immutable target. A fresh show is for review, never
// an automatic replacement of the question a composed answer was written for.
void Backend::openReply(int id) {
    if (m_replyBusy || id <= 0)
        return;
    m_replyId = id;
    m_replyTarget = {{"id", id}};
    m_replyReady = false;
    m_replyError.clear();
    startReply(false);
}

void Backend::closeReply() {
    if (m_replyBusy)
        return;
    m_replyTarget.clear();
    m_replyReady = false;
    m_replyError.clear();
    emit replyChanged();
}

void Backend::sendReply(const QString &text) {
    if (m_replyBusy || !m_replyReady || text.trimmed().isEmpty())
        return;
    m_replyText = text; // Deliberately preserve whitespace and all Unicode.
    m_replyError.clear();
    startReply(true);
}

void Backend::startReply(bool sending) {
    m_replyBusy = true;
    m_replyPhase = sending ? ReplyPhase::Check : ReplyPhase::Load;
    emit replyChanged();
    if (m_kanabun.isEmpty()) {
        failReply(tr("kanabun is not installed."));
        return;
    }
    m_replyTimeout.start();
    next();
}

// One kanabun command per phase: show to load, show again to check that the
// question is still the one on screen, then answer or note to write.
void Backend::runReply() {
    m_replyBuffer.clear();
    const QString id = QString::number(m_replyId);
    if (m_replyPhase != ReplyPhase::Write) {
        m_replyProcess.start(m_kanabun, {"show", id, "--json"});
        return;
    }
    // After "--" the text is never read as an option, whatever it starts with.
    const bool answering = m_replyTarget.value("answering").toBool();
    m_replyProcess.start(m_kanabun, {answering ? "answer" : "note", id, "--", m_replyText});
}

void Backend::stopReply() {
    m_replyTimeout.stop();
    m_replyBusy = false;
    m_replyPhase = ReplyPhase::Idle;
    // Reap before allowing another session to reuse the process.
    if (m_replyProcess.state() != QProcess::NotRunning) {
        m_replyProcess.kill();
        m_replyProcess.waitForFinished(1000);
    }
}

void Backend::failReply(const QString &message) {
    stopReply();
    m_replyReady = false; // Explicit reload/review is required after any error.
    m_replyError = message;
    emit replyChanged();
    next();
}

void Backend::finishReply(int exitCode) {
    const QString errorOutput = QString::fromUtf8(m_replyProcess.readAllStandardError()).simplified().left(300);
    if (exitCode != 0) {
        failReply(tr("Reply failed: %1").arg(errorOutput.isEmpty() ? tr("kanabun failed.") : errorOutput));
        return;
    }
    if (m_replyPhase == ReplyPhase::Write) {
        const int id = m_replyId;
        stopReply();
        m_replyReady = false;
        m_replyText.clear();
        emit replyChanged();
        emit replySent(id);
        refresh();
        return;
    }
    const auto taskDoc = QJsonDocument::fromJson(m_replyBuffer);
    const auto task = taskDoc.object();
    const auto choices = task.value("choices");
    bool valid = taskDoc.isObject() && task.value("id").toInt() == m_replyId
        && task.value("title").isString() && statuses().contains(task.value("status").toString())
        && (task.value("question").isNull() || task.value("question").isString() || task.value("question").isUndefined())
        && (choices.isUndefined() || choices.isNull() || choices.isArray());
    for (const auto &choice : choices.toArray())
        valid = valid && choice.isString() && !choice.toString().trimmed().isEmpty();
    if (!valid) {
        failReply(tr("Invalid reply from kanabun."));
        return;
    }
    const bool question = task.value("status") == "needs_human"
        && !task.value("question").toString().trimmed().isEmpty();
    if (m_replyPhase == ReplyPhase::Load) {
        m_replyTarget = {{"id", m_replyId}, {"title", task.value("title").toString()},
                         {"question", task.value("question").toString()},
                         {"choices", choices.toArray().toVariantList()},
                         {"asked_at", task.value("status_changed_at").toString()},
                         {"answering", question}};
        stopReply();
        m_replyReady = true;
        emit replyChanged();
        next();
        return;
    }
    // kanabun moves status_changed_at whenever a request is asked again.
    const bool answering = m_replyTarget.value("answering").toBool();
    if (question != answering || (answering &&
        (task.value("status_changed_at").toString() != m_replyTarget.value("asked_at").toString()
         || task.value("question").toString() != m_replyTarget.value("question").toString()
         || choices.toArray() != QJsonArray::fromVariantList(m_replyTarget.value("choices").toList())))) {
        failReply(tr("The question changed. Reload and review it before sending."));
        return;
    }
    m_replyPhase = ReplyPhase::Write;
    runReply();
}
