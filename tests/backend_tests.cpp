#include <ctime>
#include <QtTest>
#include <QTemporaryDir>
#include <QJsonArray>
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
    void task(bool question = true, QString asked = "2026-11-29T00:00:00.000Z") {
        put("task", QJsonDocument(QJsonObject{{"id",7},{"title","固定 target"},{"status",question?"needs_human":"doing"},
            {"assignee","worker"},{"question",question?"Full\n質問 <b>plain</b>":""},
            {"choices",QJsonArray{"Yes","No","別の回答"}},{"status_changed_at",asked}}).toJson());
    }
    static QByteArray wrote(const char *command) { return QByteArray("{\"name\":\"")+command+"\""; }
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
        QVERIFY(QFile::copy(QFINDTESTDATA("fake_reply.py"),command));
        QVERIFY(QFile::setPermissions(command,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner));
    }
    void timestampsBecomeLocalTimeInTheLocale() {
        qputenv("TZ","Asia/Tokyo");
        tzset();
        QCOMPARE(Backend::localTime("2026-11-23T03:48:45.127Z",QLocale("ja_JP")),QString("2026/11/23 12:48"));
        QCOMPARE(Backend::localTime("2026-11-24T14:13:25.1Z",QLocale("en_US")),QString::fromUtf8("11/24/26 11:13\u202fPM"));
        QCOMPARE(Backend::localTime("2026-11-28",QLocale("ja_JP")),QString("2026/11/28"));
        QCOMPARE(Backend::localTime("someday",QLocale("ja_JP")),QString("someday"));
    }
    void detailFullReadAndReload() {
        QFile::remove(command);
        QVERIFY(QFile::copy(QFINDTESTDATA("fake_show.py"),command));
        QVERIFY(QFile::setPermissions(command,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner));
        put("task",R"({"id":7,"title":"Full\n題 <b>","status":"doing","project":null,"assignee":"worker",
            "body":"本文\nsecond <b>literal</b>","question":"質問\n?","result":"結果\n終",
            "notes":[{"author":"人","created_at":"2026-11-29","body":"一\n<b>二</b>"},
                     {"author":null,"created_at":"2026-11-30","body":"last"}],"question_token":"secret"})");
        Backend b(command);
        QVERIFY2(QMetaObject::invokeMethod(&b,"openDetails",Q_ARG(int,7)),"Backend must expose openDetails");
        QTRY_VERIFY(!b.property("detailBusy").toBool());
        auto t=b.property("detailTask").toMap();
        QCOMPARE(t["title"].toString(),QString("Full\n題 <b>"));
        QCOMPARE(t["body"].toString(),QString("本文\nsecond <b>literal</b>"));
        QCOMPARE(t["question"].toString(),QString("質問\n?"));
        QCOMPARE(t["result"].toString(),QString("結果\n終"));
        QCOMPARE(t["notes"].toList().size(),2);
        QCOMPARE(t["notes"].toList()[0].toMap()["body"].toString(),QString("一\n<b>二</b>"));
        QVERIFY(!t.contains("question_token"));
        task(false); put("task",R"({"id":7,"title":"fresh","status":"done","notes":[]})");
        QVERIFY(QMetaObject::invokeMethod(&b,"openDetails",Q_ARG(int,7)));
        QVERIFY(b.property("detailTask").toMap().isEmpty());
        QTRY_VERIFY(!b.property("detailBusy").toBool());
        QCOMPARE(b.property("detailTask").toMap()["title"].toString(),QString("fresh"));
        for (auto line:calls().split('\n')) {
            if(line.isEmpty()) continue;
            auto args=QJsonDocument::fromJson(line).array();
            QVERIFY(args==QJsonArray({"ls","--all","--json"}) || args==QJsonArray({"show","7","--json"}));
        }
    }
    void detailFailure_data() {
        QTest::addColumn<QByteArray>("mode"); QTest::addColumn<QByteArray>("json");
        for(auto mode:{"error","crash","oversize","timeout"})
            QTest::newRow(mode)<<QByteArray(mode)<<QByteArray("{}");
        for(auto json:{"null","[]","broken","{}",
            "{\"id\":8,\"title\":\"wrong\",\"status\":\"todo\",\"notes\":[]}",
            "{\"id\":7,\"title\":\"bad\",\"status\":\"todo\",\"notes\":[{}]}",
            "{\"id\":7,\"title\":\"bad\",\"status\":\"todo\",\"notes\":{}}"})
            QTest::newRow(json)<<QByteArray("ok")<<QByteArray(json);
    }
    void detailFailure() {
        QFETCH(QByteArray,mode); QFETCH(QByteArray,json);
        QFile::remove(command); QVERIFY(QFile::copy(QFINDTESTDATA("fake_show.py"),command));
        QVERIFY(QFile::setPermissions(command,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner));
        put("mode",mode); put("task",json); Backend b(command);
        QVERIFY(QMetaObject::invokeMethod(&b,"openDetails",Q_ARG(int,7)));
        QTRY_VERIFY_WITH_TIMEOUT(!b.property("detailBusy").toBool(),15000);
        QVERIFY(!b.property("detailError").toString().isEmpty());
        QVERIFY(b.property("detailTask").toMap().isEmpty());
        put("mode","ok"); put("task",R"({"id":7,"title":"retry","status":"todo","notes":[]})");
        QVERIFY(QMetaObject::invokeMethod(&b,"openDetails",Q_ARG(int,7)));
        QTRY_VERIFY(!b.property("detailBusy").toBool());
        QVERIFY(b.property("detailError").toString().isEmpty());
        QCOMPARE(b.property("detailTask").toMap()["id"].toInt(),7);
    }
    void detailSwitchAndCloseCancelOldWork() {
        QFile::remove(command); QVERIFY(QFile::copy(QFINDTESTDATA("fake_show.py"),command));
        QVERIFY(QFile::setPermissions(command,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner));
        put("mode","slow"); Backend b(command);
        QVERIFY(QMetaObject::invokeMethod(&b,"openDetails",Q_ARG(int,7)));
        QVERIFY(b.property("detailBusy").toBool());
        QTest::qWait(100);
        QVERIFY(QMetaObject::invokeMethod(&b,"closeDetails"));
        QVERIFY(!b.property("detailBusy").toBool());
        QVERIFY(b.property("detailTask").toMap().isEmpty());
        put("mode","ok"); put("task",R"({"id":9,"title":"next","status":"todo","notes":[]})");
        QVERIFY(QMetaObject::invokeMethod(&b,"openDetails",Q_ARG(int,9)));
        QTRY_COMPARE(b.property("detailTask").toMap()["id"].toInt(),9);
        put("mode","slow");
        QVERIFY(QMetaObject::invokeMethod(&b,"openDetails",Q_ARG(int,7)));
        QVERIFY(b.property("detailTask").toMap().isEmpty());
        QVERIFY(QMetaObject::invokeMethod(&b,"openDetails",Q_ARG(int,9)));
        QTRY_COMPARE_WITH_TIMEOUT(b.property("detailTask").toMap()["id"].toInt(),9,4000);
        QVERIFY(QMetaObject::invokeMethod(&b,"closeDetails"));
        QVERIFY(b.property("detailTask").toMap().isEmpty());
        QVERIFY(b.property("detailError").toString().isEmpty());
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
            if(obj["name"]!="answer") continue;
            writes++;
            QCOMPARE(obj["arguments"].toArray(),(QJsonArray{"7","--",text}));
        }
        QCOMPARE(writes,1);
    }
    void memoRechecksAndRoutes() {
        task(false); Backend b(command); QVERIFY(open(b));
        QTRY_VERIFY(b.property("replyReady").toBool());
        QSignalSpy sent(&b,SIGNAL(replySent(int)));
        QMetaObject::invokeMethod(&b,"sendReply",Q_ARG(QString,QString("memo\n続き")));
        QTRY_COMPARE(sent.size(),1);
        QVERIFY(calls().contains(wrote("note"))); QVERIFY(!calls().contains(wrote("answer")));
        QCOMPARE(calls().count(wrote("show")),2);
    }
    void replacedQuestionBlocksMemo() {
        task(false); Backend b(command); QVERIFY(open(b));
        QTRY_VERIFY(b.property("replyReady").toBool());
        task(true); QMetaObject::invokeMethod(&b,"sendReply",Q_ARG(QString,QString("draft")));
        QTRY_VERIFY(!b.property("replyError").toString().isEmpty());
        QVERIFY(!calls().contains(wrote("note"))); QVERIFY(!calls().contains(wrote("answer")));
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
    void reaskedQuestionRequiresExplicitReview() {
        Backend b(command); QVERIFY(open(b));
        QTRY_VERIFY(b.property("replyReady").toBool());
        task(true,"2026-11-30T00:00:00.000Z");
        QMetaObject::invokeMethod(&b,"sendReply",Q_ARG(QString,QString("old draft")));
        QTRY_VERIFY(!b.property("replyError").toString().isEmpty());
        QVERIFY(!calls().contains(wrote("answer")));
        QCOMPARE(b.property("replyTarget").toMap()["asked_at"].toString(),QString("2026-11-29T00:00:00.000Z"));
        QMetaObject::invokeMethod(&b,"sendReply",Q_ARG(QString,QString("old draft")));
        QVERIFY(!b.property("replyBusy").toBool());
        QVERIFY(open(b)); QTRY_VERIFY(b.property("replyReady").toBool());
        QCOMPARE(b.property("replyTarget").toMap()["asked_at"].toString(),QString("2026-11-30T00:00:00.000Z"));
        QVERIFY(!calls().contains(wrote("answer")));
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
        QVERIFY(!calls().contains(wrote("answer")));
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
    void failure_data() {
        QTest::addColumn<QByteArray>("mode");
        for(auto s:{"error","malformed","crash","stale","timeout","bad-choices"})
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
    void realKanabunWithIsolatedDatabase() {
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
        QCOMPARE(notes.first().toObject()["body"].toString(),answer);
        // kanabun reports it as the answer to the current request.
        QCOMPARE(after["answer"].toObject()["body"].toString(),answer);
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
        QVERIFY(!calls().contains(wrote("answer")));
        Backend missing("/nonexistent/kanabun"); QVERIFY(open(missing));
        QTRY_VERIFY(!missing.property("replyError").toString().isEmpty());
    }
};
QTEST_GUILESS_MAIN(BackendTests)
#include "backend_tests.moc"
