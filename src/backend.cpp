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
    m_replyTimeout.setSingleShot(true);
    m_replyTimeout.setInterval(10000);
    connect(&m_replyTimeout, &QTimer::timeout, this, [this] {
        failReply(tr("Reply timed out. Delivery may be uncertain; check the task before retrying."));
    });
    connect(&m_replyProcess, &QProcess::started, this, [this] {
        replyRequest("initialize", {{"protocolVersion", "2025-11-25"},
            {"capabilities", QJsonObject{}},
            {"clientInfo", QJsonObject{{"name", "omabun"}, {"version", "1"}}}});
    });
    connect(&m_replyProcess, &QProcess::readyReadStandardOutput, this, &Backend::readReply);
    // Drain stderr without retaining potentially unbounded process output.
    connect(&m_replyProcess, &QProcess::readyReadStandardError, this, [this] {
        m_replyProcess.readAllStandardError();
    });
    connect(&m_replyProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (m_replyBusy)
            failReply(tr("Could not run reply service. Check the task before retrying."));
    });
    connect(&m_replyProcess, &QProcess::finished, this, [this](int, QProcess::ExitStatus) {
        if (m_replyBusy)
            failReply(tr("Reply service stopped. Delivery may be uncertain; check the task before retrying."));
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
    disconnect(&m_replyProcess, nullptr, this, nullptr);
    m_replyProcess.kill();
    m_replyProcess.waitForFinished(1000);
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
            // Which model the assignee runs on; empty until kanabun records it.
            {"model", oneLine(task.value("model")).left(80)},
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
        if (m_replyPhase == ReplyPhase::Initialize && m_replyProcess.state() == QProcess::NotRunning)
            m_replyProcess.start(m_kanabun, {"mcp", "--intake"});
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
// an automatic token replacement for a previously composed answer.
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
    m_replySending = sending;
    m_replyBusy = true;
    m_replyBuffer.clear();
    m_replyPhase = ReplyPhase::Initialize;
    emit replyChanged();
    if (m_kanabun.isEmpty()) {
        failReply(tr("kanabun is not installed."));
        return;
    }
    m_replyTimeout.start();
    next();
}

void Backend::replyRequest(const QString &method, const QJsonObject &params) {
    QJsonObject request{{"jsonrpc", "2.0"}, {"id", ++m_rpcId}, {"method", method}, {"params", params}};
    m_replyProcess.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
}

void Backend::replyTool(const QString &name, const QJsonObject &args) {
    replyRequest("tools/call", {{"name", name}, {"arguments", args}});
}

void Backend::stopReply() {
    m_replyTimeout.stop();
    m_replyBusy = false;
    m_replyPhase = ReplyPhase::Idle;
    // Reap before allowing another session to reuse the process.
    m_replyProcess.kill();
    m_replyProcess.waitForFinished(1000);
}

void Backend::failReply(const QString &message) {
    stopReply();
    m_replyReady = false; // Explicit reload/review is required after any error.
    m_replyError = message;
    emit replyChanged();
    next();
}

void Backend::readReply() {
    m_replyBuffer += m_replyProcess.readAllStandardOutput();
    if (m_replyBuffer.size() > 4 * 1024 * 1024) {
        failReply(tr("Invalid reply from kanabun."));
        return;
    }
    while (m_replyBusy && m_replyBuffer.contains('\n')) {
        const int end = m_replyBuffer.indexOf('\n');
        const QByteArray line = m_replyBuffer.left(end);
        m_replyBuffer.remove(0, end + 1);
        QJsonParseError parseError;
        const auto doc = QJsonDocument::fromJson(line, &parseError);
        const auto obj = doc.object();
        if (parseError.error != QJsonParseError::NoError || !doc.isObject()
            || obj.value("jsonrpc") != "2.0" || obj.value("id").toInt(-1) != m_rpcId) {
            failReply(tr("Invalid reply from kanabun."));
            return;
        }
        if (obj.contains("error")) {
            failReply(tr("Reply failed: %1").arg(obj.value("error").toObject().value("message").toString()));
            return;
        }
        if (!obj.value("result").isObject()) {
            failReply(tr("Invalid reply from kanabun."));
            return;
        }
        const auto result = obj.value("result").toObject();
        if (m_replyPhase == ReplyPhase::Initialize) {
            if (!result.value("protocolVersion").isString() || !result.value("capabilities").isObject()) {
                failReply(tr("Invalid reply from kanabun."));
                return;
            }
            m_replyProcess.write("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}\n");
            m_replyPhase = m_replySending ? ReplyPhase::Check : ReplyPhase::Load;
            replyTool("show_task", {{"id", m_replyId}});
            continue;
        }
        const auto content = result.value("content").toArray();
        if ((result.contains("isError") && !result.value("isError").isBool()) || content.isEmpty() || content.first().toObject().value("type") != "text"
            || !content.first().toObject().value("text").isString()) {
            failReply(tr("Invalid reply from kanabun."));
            return;
        }
        const QString text = content.first().toObject().value("text").toString();
        if (result.value("isError").toBool()) {
            failReply(tr("Reply failed: %1").arg(text));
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
            continue;
        }
        const auto taskDoc = QJsonDocument::fromJson(text.toUtf8());
        const auto task = taskDoc.object();
        if (!taskDoc.isObject() || task.value("id").toInt() != m_replyId
            || !task.value("title").isString() || !statuses().contains(task.value("status").toString())
            || !(task.value("question").isNull() || task.value("question").isString()
                 || task.value("question").isUndefined())) {
            failReply(tr("Invalid reply from kanabun."));
            return;
        }
        const auto choices = task.value("choices");
        bool validChoices = choices.isUndefined() || choices.isNull() || choices.isArray();
        for (const auto &choice : choices.toArray())
            validChoices = validChoices && choice.isString() && !choice.toString().trimmed().isEmpty();
        if (!validChoices) {
            failReply(tr("Invalid reply from kanabun."));
            return;
        }
        const bool question = task.value("status") == "needs_human"
            && !task.value("question").toString().trimmed().isEmpty();
        if (m_replyPhase == ReplyPhase::Load) {
            m_replyTarget = task.toVariantMap();
            m_replyTarget.insert("answering", question);
            if (question && task.value("question_token").toString().isEmpty()) {
                failReply(tr("Question token is missing. Reload and review the question."));
                return;
            }
            stopReply();
            m_replyReady = true;
            emit replyChanged();
            next();
        } else {
            const bool answering = m_replyTarget.value("answering").toBool();
            if (question != answering || (answering &&
                (task.value("question_token").toString() != m_replyTarget.value("question_token").toString()
                 || task.value("question").toString() != m_replyTarget.value("question").toString()
                 || task.value("choices").toArray() != QJsonArray::fromVariantList(m_replyTarget.value("choices").toList())))) {
                failReply(tr("The question changed. Reload and review it before sending."));
                return;
            }
            QJsonObject args{{"id", m_replyId}, {"text", m_replyText}};
            if (answering)
                args.insert("question_token", m_replyTarget.value("question_token").toString());
            m_replyPhase = ReplyPhase::Write;
            replyTool(answering ? "record_answer" : "add_note", args);
        }
    }
}
