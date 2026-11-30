#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickItem>
#include <QQuickWindow>

#include "backend.h"
#include "theme.h"
#include "translator.h"

class OmabunTests : public QObject {
    Q_OBJECT

private slots:
    void boardGroupsByStatusNewestFirst()
    {
        bool ok = false;
        const auto columns = Backend::parseBoard(R"([
            {"id": 1, "title": "old", "project": "a", "status": "todo"},
            {"id": 3, "title": "new\n line", "project": "a", "status": "todo"},
            {"id": 2, "title": "ask", "project": "b", "status": "needs_human", "question": "which?"},
            {"id": 0, "title": "no id", "status": "todo"},
            {"id": 9, "title": "odd", "status": "elsewhere"}
        ])", &ok);
        QVERIFY(ok);
        QCOMPARE(columns.size(), 4);
        const auto todo = columns.at(0).toMap();
        QCOMPARE(todo.value("status").toString(), QString("todo"));
        const auto tasks = todo.value("tasks").toList();
        QCOMPARE(tasks.size(), 2);
        QCOMPARE(tasks.at(0).toMap().value("id").toInt(), 3);
        QCOMPARE(tasks.at(0).toMap().value("title").toString(), QString("new line"));
        QCOMPARE(columns.at(2).toMap().value("tasks").toList().at(0).toMap().value("question").toString(),
                 QString("which?"));
    }

    void boardRejectsWhatIsNotAList()
    {
        bool ok = true;
        Backend::parseBoard("kanabun: no such table", &ok);
        QVERIFY(!ok);
    }

    void doneColumnKeepsTheLatest()
    {
        QByteArray json = "[";
        for (int id = 1; id <= 80; ++id)
            json += QByteArray(id > 1 ? "," : "") + "{\"id\":" + QByteArray::number(id) + ",\"status\":\"done\"}";
        json += "]";
        const auto done = Backend::parseBoard(json).at(3).toMap();
        QCOMPARE(done.value("total").toInt(), 80);
        QCOMPARE(done.value("tasks").toList().size(), 50);
        QCOMPARE(done.value("tasks").toList().at(0).toMap().value("id").toInt(), 80);
    }

    // A fake kanabun that records what it was asked and lists one task.
    void changesRunKanabunThenReadAgain()
    {
        QTemporaryDir dir;
        const QString log = dir.filePath("log"), command = dir.filePath("kanabun");
        write(command, "#!/bin/sh\nprintf '%s\\n' \"$*\" >> '" + log.toUtf8() + "'\n"
                       "[ \"$1\" = ls ] && echo '[{\"id\":5,\"title\":\"t\",\"project\":\"p\",\"status\":\"doing\"}]'\n"
                       "[ \"$1\" = rm ] && { echo 'task #7 not found' >&2; exit 1; }\nexit 0\n");
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        Backend backend(command);
        QTRY_COMPARE(backend.columns().size(), 4);
        QCOMPARE(backend.projects(), QStringList{"p"});

        backend.add(" --title ", "p");
        backend.setStatus(5, "done");
        backend.setStatus(5, "nonsense");
        backend.update(5, "", "p");
        backend.remove(7);
        QTRY_COMPARE(backend.error(), QString("task #7 not found"));

        QFile file(log);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString calls = QString::fromUtf8(file.readAll());
        QVERIFY(calls.contains("add --project p -- --title\n"));
        QVERIFY(calls.contains("update 5 --status done\n"));
        QVERIFY(!calls.contains("nonsense"));
        QVERIFY(!calls.contains("--title  "));
        QVERIFY(calls.contains("rm 7\n"));
    }

    void missingKanabunIsReported()
    {
        Backend backend("/nonexistent/kanabun");
        QTRY_VERIFY(!backend.error().isEmpty());
    }

    // This test requires a GUI and must only run through omabox.
    void replyDraftSurvivesErrorAndExplicitReload()
    {
        QTemporaryDir dir;
        const auto command=dir.filePath("kanabun");
        QVERIFY(QFile::copy(QFINDTESTDATA("fake_reply.py"),command));
        QVERIFY(QFile::setPermissions(command,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner));
        write(dir.filePath("mode"),"ok");
        write(dir.filePath("task"),R"({"id":7,"title":"target","status":"needs_human",
            "question":"Full\n<b>plain</b>","status_changed_at":"2026-11-29T00:00:00.000Z","choices":["Yes","No","Other"]})");
        Backend backend(command);
        Theme theme(dir.path(),nullptr,"/nonexistent/hyprctl");
        QQuickStyle::setStyle("Material");
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backend",&backend);
        engine.rootContext()->setContextProperty("theme",&theme);
        engine.load(QUrl::fromLocalFile(QFINDTESTDATA("../src/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
        QObject *window=engine.rootObjects().first();
        QVERIFY(QMetaObject::invokeMethod(window,"openReply",Q_ARG(QVariant,7)));
        QTRY_VERIFY(backend.replyReady());
        auto dialog=window->findChild<QObject*>("replyDialog");
        auto field=window->findChild<QObject*>("replyField");
        auto send=window->findChild<QObject*>("replySend");
        auto reload=window->findChild<QObject*>("replyReload");
        QVERIFY(dialog && field && send && reload);
        // Repeater delegates have a visual parent independent of QObject ownership.
        // Start at popup contentItem, which may be reparented into the overlay.
        QQuickItem *yes=nullptr;
        QTRY_VERIFY((yes=findVisualChild(dialog->property("contentItem").value<QQuickItem*>(),
                                        QStringLiteral("replyChoice:Yes"))));
        QTRY_VERIFY(dialog->property("visible").toBool());
        QVERIFY(!window->property("boardKeys").toBool());
        QVERIFY(!send->property("enabled").toBool());
        field->setProperty("text",QString("draft\n本文"));
        window->setProperty("selectedId",99);
        write(dir.filePath("mode"),"stale");
        QVERIFY(QMetaObject::invokeMethod(send,"clicked"));
        QTRY_VERIFY(!backend.replyError().isEmpty());
        QCOMPARE(field->property("text").toString(),QString("draft\n本文"));
        QVERIFY(dialog->property("visible").toBool());
        QCOMPARE(dialog->property("taskId").toInt(),7);
        QVERIFY(!send->property("enabled").toBool());
        write(dir.filePath("mode"),"ok");
        QVERIFY(QMetaObject::invokeMethod(reload,"clicked"));
        QTRY_VERIFY(backend.replyReady());
        QCOMPARE(field->property("text").toString(),QString("draft\n本文"));
        // A choice is sent as it is, at once, without the Send button.
        QTRY_VERIFY((yes=findVisualChild(dialog->property("contentItem").value<QQuickItem*>(),
                                        QStringLiteral("replyChoice:Yes"))));
        QVERIFY(QMetaObject::invokeMethod(yes,"clicked"));
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QCOMPARE(field->property("text").toString(),QString());
        QTRY_VERIFY(window->property("boardKeys").toBool());
        QFile calls(dir.filePath("calls"));
        QVERIFY(calls.open(QIODevice::ReadOnly));
        const QByteArray log=calls.readAll();
        QVERIFY2(log.count(R"({"name":"answer","arguments":["7","--","Yes"]})")==1,log.constData());
    }

    void choiceInDetailsAnswersAtOnce()
    {
        QTemporaryDir dir;
        const auto command=dir.filePath("kanabun");
        QVERIFY(QFile::copy(QFINDTESTDATA("fake_reply.py"),command));
        QVERIFY(QFile::setPermissions(command,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner));
        write(dir.filePath("mode"),"ok");
        write(dir.filePath("task"),R"({"id":7,"title":"target","status":"needs_human","question":"Which?",
            "status_changed_at":"2026-11-29T00:00:00.000Z","choices":["Yes","No"],"notes":[]})");
        Backend backend(command);
        Theme theme(dir.path(),nullptr,"/nonexistent/hyprctl");
        QQuickStyle::setStyle("Material");
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backend",&backend);
        engine.rootContext()->setContextProperty("theme",&theme);
        engine.load(QUrl::fromLocalFile(QFINDTESTDATA("../src/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
        QObject *window=engine.rootObjects().first();
        QVERIFY(QMetaObject::invokeMethod(window,"openDetails",Q_ARG(QVariant,7)));
        auto dialog=window->findChild<QObject*>("detailsDialog");
        auto replyDialog=window->findChild<QObject*>("replyDialog");
        QVERIFY(dialog && replyDialog);
        QQuickItem *no=nullptr;
        QTRY_VERIFY((no=findVisualChild(dialog->property("contentItem").value<QQuickItem*>(),
                                       QStringLiteral("detailsChoice:No"))));
        QSignalSpy sent(&backend,SIGNAL(replySent(int)));
        QVERIFY(QMetaObject::invokeMethod(no,"clicked"));
        QTRY_COMPARE(sent.size(),1);
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QTRY_VERIFY(!replyDialog->property("visible").toBool());
        QTRY_VERIFY(window->property("boardKeys").toBool());
        QFile calls(dir.filePath("calls"));
        QVERIFY(calls.open(QIODevice::ReadOnly));
        const QByteArray log=calls.readAll();
        QVERIFY2(log.count(R"({"name":"answer","arguments":["7","--","No"]})")==1,log.constData());
        QCOMPARE(log.count(R"("name":"answer")"),1);
    }

    void detailsDialogShowsLiteralContentAndKeepsTarget()
    {
        QTemporaryDir dir;
        const auto command=dir.filePath("kanabun");
        QVERIFY(QFile::copy(QFINDTESTDATA("fake_show.py"),command));
        QVERIFY(QFile::setPermissions(command,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner));
        write(dir.filePath("mode"),"ok");
        auto task=QJsonDocument::fromJson(R"({"id":7,"title":"題 <b>literal</b>","project":"p","status":"doing","assignee":"人",
            "body":"本文1\n本文2 <b>literal</b>","question":"質問\n続き","result":"結果\n終わり",
            "notes":[{"author":"A","created_at":"2026-11-28","body":"first\n<b>note</b>"},
                     {"author":"B","created_at":"2026-11-29","body":"second note"}]})").object();
        const QString longTitle=QStringLiteral("題 <b>literal</b> 長い題名 ").repeated(80);
        task["title"]=longTitle;
        auto notes=task["notes"].toArray();
        for (int i=0; i<30; ++i)
            notes.append(QJsonObject{{"author","C"},{"created_at","2026-11-29"},
                                     {"body",QString("追加コメント %1\n続き").arg(i)}});
        task["notes"]=notes;
        write(dir.filePath("task"),QJsonDocument(task).toJson());
        Backend backend(command);
        Theme theme(dir.path(),nullptr,"/nonexistent/hyprctl");
        QQuickStyle::setStyle("Material");
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backend",&backend);
        engine.rootContext()->setContextProperty("theme",&theme);
        engine.load(QUrl::fromLocalFile(QFINDTESTDATA("../src/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
        QObject *window=engine.rootObjects().first();
        QVERIFY(window->setProperty("width",720));
        QVERIFY(window->setProperty("height",420));
        QVERIFY(QMetaObject::invokeMethod(window,"openDetails",Q_ARG(QVariant,7)));
        auto dialog=window->findChild<QObject*>("detailsDialog");
        QVERIFY(dialog);
        QTRY_VERIFY(!backend.detailBusy());
        QTRY_VERIFY(dialog->property("visible").toBool());
        QVERIFY(!window->property("boardKeys").toBool());
        QCOMPARE(dialog->property("taskId").toInt(),7);
        window->setProperty("selectedId",99);
        QCOMPARE(dialog->property("taskId").toInt(),7);
        auto *content=dialog->property("contentItem").value<QQuickItem*>();
        auto *scroll=findVisualChild(content,QStringLiteral("detailsScroll"));
        QVERIFY(scroll);
        auto *viewport=scroll->property("contentItem").value<QQuickItem*>();
        QVERIFY(viewport);
        QTRY_VERIFY(viewport->height()>0);
        QTRY_VERIFY(viewport->width()>0);
        QTRY_VERIFY(viewport->property("contentHeight").toReal()>viewport->height());
        // Full title and metadata must move with the body, rather than consume the viewport.
        QVERIFY(textInTree(viewport,longTitle));
        QVERIFY(textInTree(viewport,"人"));
        QVERIFY(textInTree(dialog->property("header").value<QQuickItem*>(),"Doing"));
        QVERIFY(textInTree(content,"本文1\n本文2 <b>literal</b>"));
        QVERIFY(textInTree(content,"質問\n続き"));
        QVERIFY(textInTree(content,"結果\n終わり"));
        QVERIFY(textInTree(content,Backend::localTime("2026-11-28",QLocale())));
        QVERIFY(textInTree(content,"A"));
        QVERIFY(textInTree(content,"first\n<b>note</b>"));
        QVERIFY(textInTree(content,"second note"));
        for (int i=0; i<30; ++i)
            QVERIFY(textInTree(viewport,QString("追加コメント %1\n続き").arg(i)));
        const qreal bottom=viewport->property("contentHeight").toReal()-viewport->height();
        QVERIFY(viewport->setProperty("contentY",bottom));
        QTRY_VERIFY(viewport->property("contentY").toReal()>0);
        QTRY_VERIFY(viewport->property("atYEnd").toBool());
        QVERIFY(QMetaObject::invokeMethod(dialog,"close"));
        QTRY_VERIFY(window->property("boardKeys").toBool());
        QVERIFY(backend.detailTask().isEmpty());
    }

    void clickingACardOpensItsDetails()
    {
        QTemporaryDir dir;
        const auto command=dir.filePath("kanabun");
        QVERIFY(QFile::copy(QFINDTESTDATA("fake_show.py"),command));
        QVERIFY(QFile::setPermissions(command,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner));
        write(dir.filePath("mode"),"ok");
        write(dir.filePath("board"),R"([{"id":7,"title":"card","project":"p","status":"todo"}])");
        write(dir.filePath("task"),R"({"id":7,"title":"card","project":"p","status":"todo","body":"the body",
            "notes":[{"author":"A","created_at":"2026-11-28T03:48:45.127Z","body":"a note"}]})");
        Backend backend(command);
        Theme theme(dir.path(),nullptr,"/nonexistent/hyprctl");
        QQuickStyle::setStyle("Material");
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backend",&backend);
        engine.rootContext()->setContextProperty("theme",&theme);
        engine.load(QUrl::fromLocalFile(QFINDTESTDATA("../src/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        backend.refresh();
        QTRY_VERIFY(textInTree(window->contentItem(),"card"));
        auto dialog=window->findChild<QObject*>("detailsDialog");
        QVERIFY(dialog);
        // Wait for the card to be laid out, not merely created.
        QQuickItem *label=nullptr;
        QTRY_VERIFY((label=findText(window->contentItem(),"card")) && label->width()>0);
        const QPoint at=label->mapToScene(QPointF(4,4)).toPoint();
        QTest::mouseClick(window,Qt::LeftButton,Qt::NoModifier,at);
        QTRY_VERIFY(dialog->property("visible").toBool());
        QCOMPARE(dialog->property("taskId").toInt(),7);
        QCOMPARE(window->property("selectedId").toInt(),7);
        QTRY_VERIFY(!backend.detailBusy());
        auto *content=dialog->property("contentItem").value<QQuickItem*>();
        QVERIFY(textInTree(content,"the body"));
        QVERIFY(textInTree(content,Backend::localTime("2026-11-28T03:48:45.127Z",QLocale())));
        QVERIFY(textInTree(content,"a note"));

        // The buttons under the details act on the task that is shown.
        auto *footer=dialog->property("footer").value<QQuickItem*>();
        auto *remove=findVisualChild(footer,"detailsDelete");
        auto *reply=findVisualChild(footer,"detailsReply");
        QVERIFY(remove && reply);
        QCOMPARE(reply->property("text").toString(),QString("Reply"));
        auto deleteDialog=window->findChild<QObject*>("deleteDialog");
        QVERIFY(deleteDialog);
        QVERIFY(QMetaObject::invokeMethod(remove,"clicked"));
        QTRY_VERIFY(deleteDialog->property("visible").toBool());
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QVERIFY(QMetaObject::invokeMethod(deleteDialog,"reject"));
        QTRY_VERIFY(window->property("boardKeys").toBool());

        QVERIFY(QMetaObject::invokeMethod(window,"openDetails",Q_ARG(QVariant,7)));
        QTRY_VERIFY(dialog->property("visible").toBool());
        QVERIFY(QMetaObject::invokeMethod(reply,"clicked"));
        auto replyDialog=window->findChild<QObject*>("replyDialog");
        QTRY_VERIFY(replyDialog->property("visible").toBool());
        QCOMPARE(replyDialog->property("taskId").toInt(),7);
        QTRY_VERIFY(!dialog->property("visible").toBool());
    }

    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
    }

    void themeReadsAccent()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write("accent = \"#112233\"\n");
        colors.close();

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
    }

    void themeFollowsHyprlandRounding()
    {
        QTemporaryDir dir;
        const QString response = dir.filePath("response.json"), command = dir.filePath("hyprctl");
        auto write = [](const QString &path, const QByteArray &data) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
        };
        QVERIFY(write(command, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n"));
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(write(response, "{\"int\":0}"));

        Theme theme(dir.path(), nullptr, command);
        QCOMPARE(theme.radius(), 0);
        QVERIFY(write(response, "{\"int\":6}"));
        QTRY_COMPARE(theme.radius(), 6);
    }

    void translatorFallsBackToEnglish()
    {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "pt-BR\n");
        write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})");
        write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorPicksPluralForms()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "ru\n");
        write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"}})");
        write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        QCOMPARE(Translator::pluralCategory("ar", 11), QString("many"));
        QCOMPARE(Translator::pluralCategory("ja", 1), QString("other"));
    }

private:
    static bool textInTree(QQuickItem *item, const QString &text)
    {
        if (!item) return false;
        if (item->property("text").toString() == text) return true;
        for (auto child : item->childItems())
            if (textInTree(child,text)) return true;
        return false;
    }

    static QQuickItem *findText(QQuickItem *item, const QString &text)
    {
        if (!item) return nullptr;
        if (item->property("text").toString() == text) return item;
        for (auto child : item->childItems())
            if (auto found = findText(child,text)) return found;
        return nullptr;
    }

    static QQuickItem *findVisualChild(QQuickItem *item, const QString &objectName)
    {
        if (!item) return nullptr;
        if (item->objectName() == objectName) return item;
        for (auto child : item->childItems()) {
            if (auto found = findVisualChild(child, objectName)) return found;
        }
        return nullptr;
    }

    static void write(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(OmabunTests)
#include "omabun_tests.moc"
