#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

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
    static void write(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(OmabunTests)
#include "omabun_tests.moc"
