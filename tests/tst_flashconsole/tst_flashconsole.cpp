#include <QtTest>
#include <QApplication>
#include <QPlainTextEdit>
#include <QFontInfo>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>
#include <utility>
#include <vector>

#include "DialogFlashConsole.h"

// This executable started with --fake-esptool <script> plays esptool: the bytes below are
// what it writes on a pipe. A pause (no stream) splits the output in two reads of the dialog.
static const char *const PAUSE = nullptr;

struct FakeScript
{
    const char *name;
    std::vector<std::pair<FILE *, const char *>> writes;
};

static const std::vector<FakeScript> &fakeScripts()
{
    static const std::vector<FakeScript> scripts = {
        // Python on Windows turns every \n into \r\n, pipes included.
        {"windows", {
            {stdout, "esptool v5.2.0\r\nSerial port COM3:\r\nConnecting....\r\n"},
            {stdout, "\rWriting at 0x00010000 [>             ]   0.0% \r\n"},
            {stdout, "\rWriting at 0x00010000 [==============] 100.0% \r\n"},
            {stderr, "Warning: written on stderr\r\n"},
            {stdout, "Hash of data verified.\r"},
            {nullptr, PAUSE},
            {stdout, "\nHard resetting via RTS pin...\r\n"},
        }},
        // A terminal-like progress bar: \r and no line end until 100 %.
        {"progress", {
            {stdout, "Connecting...\n"},
            {stdout, "\r\x1b[KWriting at 0x00010000 [=====>        ]  40.0% "},
            {nullptr, PAUSE},
            {stdout, "\r\x1b[KWriting at 0x00020000 [==========>   ]  80.0% \r"},
            {nullptr, PAUSE},
            {stdout, "\x1b[KWriting at 0x00030000 [==============] 100.0% \n"},
            {stdout, "Leaving..."},
        }},
    };
    return scripts;
}

static int runFakeEsptool(const char *name)
{
    for (const FakeScript &script : fakeScripts())
    {
        if (std::strcmp(script.name, name) != 0)
            continue;
        for (const auto &w : script.writes)
        {
            if (!w.first)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(500));
                continue;
            }
            std::fputs(w.second, w.first);
            std::fflush(w.first);
        }
        return 0;
    }
    return 3;
}

class TstFlashConsole : public QObject
{
    Q_OBJECT

private slots:
    void showsOutput_data();
    void showsOutput();
    void consoleFontIsFixedPitch();
};

void TstFlashConsole::showsOutput_data()
{
    QTest::addColumn<QString>("script");
    QTest::addColumn<QStringList>("expected");

    QTest::newRow("windows line ends") << "windows" << QStringList {
        "esptool v5.2.0",
        "Serial port COM3:",
        "Connecting....",
        "Writing at 0x00010000 [>             ]   0.0% ",
        "Writing at 0x00010000 [==============] 100.0% ",
        "Warning: written on stderr",
        "Hash of data verified.",
        "Hard resetting via RTS pin...",
        "",
    };
    QTest::newRow("progress overwritten in place") << "progress" << QStringList {
        "Connecting...",
        "Writing at 0x00030000 [==============] 100.0% ",
        "Leaving...",
    };
}

void TstFlashConsole::showsOutput()
{
    QFETCH(QString, script);
    QFETCH(QStringList, expected);

    DialogFlashConsole console;
    QSignalSpy finished(&console, &DialogFlashConsole::flashFinished);
    console.startFlash(QCoreApplication::applicationFilePath(), {"--fake-esptool", script}, "test");
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 10000);
    QCOMPARE(finished.at(0).at(0).toBool(), true);

    auto *output = console.findChild<QPlainTextEdit *>("consoleOutput");
    QVERIFY(output);
    QStringList lines = output->toPlainText().split('\n');
    QVERIFY(lines.value(0).startsWith("$ "));
    lines.removeFirst();
    QCOMPARE(lines, expected);
}

void TstFlashConsole::consoleFontIsFixedPitch()
{
    DialogFlashConsole console;
    auto *output = console.findChild<QPlainTextEdit *>("consoleOutput");
    QVERIFY(output);
    QVERIFY2(QFontInfo(output->font()).fixedPitch(), qPrintable(QFontInfo(output->font()).family()));
}

int main(int argc, char *argv[])
{
    if (argc == 3 && std::strcmp(argv[1], "--fake-esptool") == 0)
        return runFakeEsptool(argv[2]);

    QApplication app(argc, argv);
    TstFlashConsole t;
    return QTest::qExec(&t, argc, argv);
}

#include "tst_flashconsole.moc"
