#include <QtTest>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QJsonObject>
#include "backend.h"

class BackendTests : public QObject {
    Q_OBJECT
    QTemporaryDir dir;
    QString command;
    void put(const QString &name, const QByteArray &data) {
        QFile f(dir.filePath(name)); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(data);
    }
    QByteArray calls() { QFile f(dir.filePath("calls")); if (!f.open(QIODevice::ReadOnly)) return {}; return f.readAll(); }
    void task(bool question = true, QString token = "opaque original") {
        put("task", QJsonDocument(QJsonObject{{"id",7},{"title","固定 target"},{"status",question?"needs_human":"doing"},
            {"assignee","worker"},{"question",question?"Full\n質問 <b>plain</b>":""},
            {"choices",QJsonArray{"Yes","No","別の回答"}},{"question_token",token}}).toJson());
    }
    bool open(Backend &b) {
        // Invoke through the metaobject so the initial red is a behavioral assertion.
        return QMetaObject::invokeMethod(&b,"openReply",Q_ARG(int,7));
    }
private slots:
    void init() {
        QVERIFY(dir.isValid());
        QFile::remove(dir.filePath("calls"));
        put("mode","ok"); task();
        command=dir.filePath("kanabun");
        QFile::remove(command);
        QVERIFY(QFile::copy(QFINDTESTDATA("fake_intake.py"),command));
        QVERIFY(QFile::setPermissions(command,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner));
    }
    void loadsLatestQuestionAndChoices() {
        Backend b(command);
        QVERIFY2(open(b),"Backend must expose openReply");
        QTRY_VERIFY(b.property("replyReady").toBool());
        auto target=b.property("replyTarget").toMap();
        QCOMPARE(target["id"].toInt(),7);
        QCOMPARE(target["question"].toString(),QString("Full\n質問 <b>plain</b>"));
        QCOMPARE(target["choices"].toList().size(),3);
    }
    void exactAnswerAndDuplicateGuard() {
        Backend b(command); QVERIFY(open(b));
        QTRY_VERIFY(b.property("replyReady").toBool());
        QSignalSpy sent(&b,SIGNAL(replySent(int)));
        QString text="  日本語\n' \" ` $(touch nope) ; <b>  ";
        QVERIFY(QMetaObject::invokeMethod(&b,"sendReply",Q_ARG(QString,text)));
        QVERIFY(b.property("replyBusy").toBool());
        QMetaObject::invokeMethod(&b,"sendReply",Q_ARG(QString,text));
        QTRY_COMPARE(sent.size(),1);
        QTRY_VERIFY(calls().count("\"ls\"")>=2);
        int writes=0;
        for(auto line:calls().split('\n')) {
            auto obj=QJsonDocument::fromJson(line).object();
            if(obj["name"]!="record_answer") continue;
            writes++;
            auto a=obj["arguments"].toObject();
            QCOMPARE(a["text"].toString(),text); QCOMPARE(a["id"].toInt(),7);
            QCOMPARE(a["question_token"].toString(),QString("opaque original"));
            QCOMPARE(a.size(),3);
        }
        QCOMPARE(writes,1);
    }
    void memoRechecksAndRoutes() {
        task(false); Backend b(command); QVERIFY(open(b));
        QTRY_VERIFY(b.property("replyReady").toBool());
        QSignalSpy sent(&b,SIGNAL(replySent(int)));
        QMetaObject::invokeMethod(&b,"sendReply",Q_ARG(QString,QString("memo\n続き")));
        QTRY_COMPARE(sent.size(),1);
        QVERIFY(calls().contains("add_note")); QVERIFY(!calls().contains("record_answer"));
        QCOMPARE(calls().count("show_task"),2);
    }
    void replacedQuestionBlocksMemo() {
        task(false); Backend b(command); QVERIFY(open(b));
        QTRY_VERIFY(b.property("replyReady").toBool());
        task(true); QMetaObject::invokeMethod(&b,"sendReply",Q_ARG(QString,QString("draft")));
        QTRY_VERIFY(!b.property("replyError").toString().isEmpty());
        QVERIFY(!calls().contains("add_note")); QVERIFY(!calls().contains("record_answer"));
        QVERIFY(!b.property("replyReady").toBool());
    }
    void originalTargetSurvivesPendingReopenAndClose() {
        Backend b(command); QVERIFY(open(b));
        QTRY_VERIFY(b.property("replyReady").toBool());
        QSignalSpy sent(&b,SIGNAL(replySent(int)));
        QMetaObject::invokeMethod(&b,"sendReply",Q_ARG(QString,QString("answer")));
        QMetaObject::invokeMethod(&b,"openReply",Q_ARG(int,99));
        QMetaObject::invokeMethod(&b,"closeReply");
        QTRY_COMPARE(sent.size(),1);
        QCOMPARE(sent.first().first().toInt(),7);
        QCOMPARE(b.property("replyTarget").toMap()["id"].toInt(),7);
        QMetaObject::invokeMethod(&b,"closeReply");
        QVERIFY(b.property("replyTarget").toMap().isEmpty());
    }
    void changedTokenRequiresExplicitReview() {
        Backend b(command); QVERIFY(open(b));
        QTRY_VERIFY(b.property("replyReady").toBool());
        task(true,"new opaque");
        QMetaObject::invokeMethod(&b,"sendReply",Q_ARG(QString,QString("old draft")));
        QTRY_VERIFY(!b.property("replyError").toString().isEmpty());
        QVERIFY(!calls().contains("record_answer"));
        QCOMPARE(b.property("replyTarget").toMap()["question_token"].toString(),QString("opaque original"));
        QMetaObject::invokeMethod(&b,"sendReply",Q_ARG(QString,QString("old draft")));
        QVERIFY(!b.property("replyBusy").toBool());
        QVERIFY(open(b)); QTRY_VERIFY(b.property("replyReady").toBool());
        QCOMPARE(b.property("replyTarget").toMap()["question_token"].toString(),QString("new opaque"));
        QVERIFY(!calls().contains("record_answer"));
    }
    void changedChoicesRequireReview() {
        Backend b(command); QVERIFY(open(b));
        QTRY_VERIFY(b.property("replyReady").toBool());
        QFile f(dir.filePath("task")); QVERIFY(f.open(QIODevice::ReadOnly));
        auto obj=QJsonDocument::fromJson(f.readAll()).object(); f.close();
        obj["choices"]=QJsonArray{"different"};
        put("task",QJsonDocument(obj).toJson());
        QMetaObject::invokeMethod(&b,"sendReply",Q_ARG(QString,QString("Yes")));
        QTRY_VERIFY(!b.property("replyError").toString().isEmpty());
        QVERIFY(!calls().contains("record_answer"));
    }
    void questionWithoutChoicesAllowsFreeText() {
        QFile f(dir.filePath("task")); QVERIFY(f.open(QIODevice::ReadOnly));
        auto obj=QJsonDocument::fromJson(f.readAll()).object(); f.close();
        obj.remove("choices");
        put("task",QJsonDocument(obj).toJson());
        Backend b(command); QVERIFY(open(b));
        QTRY_VERIFY(b.property("replyReady").toBool());
        QSignalSpy sent(&b,SIGNAL(replySent(int)));
        QMetaObject::invokeMethod(&b,"sendReply",Q_ARG(QString,QString("free text")));
        QTRY_VERIFY_WITH_TIMEOUT(!b.property("replyBusy").toBool(),2000);
        QCOMPARE(sent.size(),1);
    }
    void missingTokenFailsClosed() {
        task(true,""); Backend b(command); QVERIFY(open(b));
        QTRY_VERIFY(!b.property("replyError").toString().isEmpty());
        QVERIFY(!b.property("replyReady").toBool());
    }
    void failure_data() {
        QTest::addColumn<QByteArray>("mode");
        for(auto s:{"error","rpc","malformed","crash","stale","timeout","bad-result","bad-flag","bad-choices"})
            QTest::newRow(s)<<QByteArray(s);
    }
    void failure() {
        QFETCH(QByteArray,mode);
        Backend b(command); QVERIFY(open(b));
        QTRY_VERIFY(b.property("replyReady").toBool());
        put("mode",mode);
        QSignalSpy sent(&b,SIGNAL(replySent(int)));
        QMetaObject::invokeMethod(&b,"sendReply",Q_ARG(QString,QString("keep draft")));
        QTRY_VERIFY_WITH_TIMEOUT(!b.property("replyBusy").toBool(),15000);
        QVERIFY(!b.property("replyError").toString().isEmpty());
        QCOMPARE(sent.size(),0);
        QCOMPARE(b.property("replyTarget").toMap()["id"].toInt(),7);
        QVERIFY(!b.property("replyReady").toBool());
    }
    void realIntakeWithIsolatedDatabase() {
        QString executable = QStandardPaths::findExecutable("kanabun");
        if (executable.isEmpty()) QSKIP("kanabun is unavailable");
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.remove("KANABUN_REMOTE");
        env.insert("KANABUN_DB",dir.filePath("isolated.sqlite3"));
        auto run = [&](const QStringList &args) {
            QProcess proc; proc.setProcessEnvironment(env); proc.start(executable,args);
            if (!proc.waitForFinished(5000) || proc.exitCode()!=0) return QByteArray{};
            return proc.readAllStandardOutput();
        };
        auto created=QJsonDocument::fromJson(run({"add","integration","--status","needs_human",
            "--question","Full question?","--choice","Yes","--choice","No","--assignee","worker","--json"}));
        QVERIFY2(created.isObject(),created.toJson().constData());
        const int id=created.object()["id"].toInt(); QVERIFY(id>0);
        // A wrapper limits every spawned command, including the poller, to the temp DB.
        put("real-env",QJsonDocument(QJsonObject{{"db",dir.filePath("isolated.sqlite3")},
            {"executable",executable}}).toJson());
        put("real-kanabun","#!/usr/bin/env python3\nimport os, json, sys, pathlib\n"
            "config=json.loads(pathlib.Path(__file__).with_name('real-env').read_text())\n"
            "os.environ.pop('KANABUN_REMOTE',None)\n"
            "os.environ['KANABUN_DB']=config['db']\n"
            "exe=config['executable']\n"
            "os.execv(exe,[exe]+sys.argv[1:])\n");
        const auto wrapper=dir.filePath("real-kanabun");
        QVERIFY(QFile::setPermissions(wrapper,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner));
        Backend b(wrapper);
        QVERIFY(QMetaObject::invokeMethod(&b,"openReply",Q_ARG(int,id)));
        QTRY_VERIFY(b.property("replyReady").toBool());
        QCOMPARE(b.property("replyTarget").toMap()["choices"].toList().size(),2);
        const QString answer="  回答\n' $(not executed) <b> &  ";
        QSignalSpy sent(&b,SIGNAL(replySent(int)));
        QMetaObject::invokeMethod(&b,"sendReply",Q_ARG(QString,answer));
        QTRY_COMPARE(sent.size(),1);
        auto after=QJsonDocument::fromJson(run({"show",QString::number(id),"--json"})).object();
        QCOMPARE(after["status"].toString(),QString("needs_human"));
        QCOMPARE(after["assignee"].toString(),QString("worker"));
        auto notes=after["notes"].toArray(); QCOMPARE(notes.size(),1);
        QVERIFY2(notes.first().toObject()["body"].toString().endsWith("\n"+answer),
                 QJsonDocument(after).toJson().constData());
        QVERIFY(!run({"update",QString::number(id),"--status","doing","--question","","--json"}).isEmpty());
        QVERIFY(QMetaObject::invokeMethod(&b,"openReply",Q_ARG(int,id)));
        QTRY_VERIFY(b.property("replyReady").toBool());
        QMetaObject::invokeMethod(&b,"sendReply",Q_ARG(QString,answer));
        QTRY_COMPARE(sent.size(),2);
        after=QJsonDocument::fromJson(run({"show",QString::number(id),"--json"})).object();
        QCOMPARE(after["status"].toString(),QString("doing"));
        QCOMPARE(after["assignee"].toString(),QString("worker"));
        notes=after["notes"].toArray(); QCOMPARE(notes.size(),2);
        bool found=false;
        for (auto n:notes)
            if (n.toObject()["body"].toString()==answer) found=true;
        QVERIFY(found);
    }
    void blankAndUnavailable() {
        Backend b(command); QVERIFY(open(b));
        QTRY_VERIFY(b.property("replyReady").toBool());
        QMetaObject::invokeMethod(&b,"sendReply",Q_ARG(QString,QString(" \n ")));
        QVERIFY(!calls().contains("record_answer"));
        Backend missing("/nonexistent/kanabun"); QVERIFY(open(missing));
        QTRY_VERIFY(!missing.property("replyError").toString().isEmpty());
    }
};
QTEST_GUILESS_MAIN(BackendTests)
#include "backend_tests.moc"
