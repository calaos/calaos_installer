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
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include "DialogFlashConsole.h"

// This executable started with --fake-esptool <script> plays esptool: the bytes below are
// what it writes on a pipe, on every platform. A pause (no stream) makes a split of the
// output in two reads of the dialog very likely, not certain.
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
        // C stdio in text mode on Windows writes "\r\n" as "\r\r\n".
        {"crcrlf", {
            {stdout, "Connecting....\r\r\nChip is ESP32-S3\r\r\n"},
        }},
        // upgrade_tool ends its progress with \r and no line end.
        {"ends-cr", {
            {stdout, "Download image... 100%\r"},
        }},
        {"done", {
            {stdout, "Done.\n"},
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
#ifdef _WIN32
        _setmode(_fileno(stdout), _O_BINARY);
        _setmode(_fileno(stderr), _O_BINARY);
#endif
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
    void sequenceKeepsEachCommandOutput_data();
    void sequenceKeepsEachCommandOutput();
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
    QTest::newRow("cr cr lf keeps the line") << "crcrlf" << QStringList {
        "Connecting....",
        "Chip is ESP32-S3",
        "",
    };
}

// "$" stands for the "$ <command>" line printed before each command.
void TstFlashConsole::sequenceKeepsEachCommandOutput_data()
{
    QTest::addColumn<QStringList>("scripts");
    QTest::addColumn<QStringList>("expected");

    QTest::newRow("pending cr") << QStringList {"ends-cr", "done"} << QStringList {
        "$", "Download image... 100%", "$", "Done.", "",
    };
    QTest::newRow("no line end") << QStringList {"progress", "done"} << QStringList {
        "$", "Connecting...", "Writing at 0x00030000 [==============] 100.0% ", "Leaving...",
        "$", "Done.", "",
    };
}

void TstFlashConsole::sequenceKeepsEachCommandOutput()
{
    QFETCH(QStringList, scripts);
    QFETCH(QStringList, expected);

    QList<QPair<QString, QStringList>> commands;
    for (const QString &script : std::as_const(scripts))
        commands.append({QCoreApplication::applicationFilePath(), {"--fake-esptool", script}});

    DialogFlashConsole console;
    QSignalSpy finished(&console, &DialogFlashConsole::flashFinished);
    console.startFlashSequence(commands, "test");
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 10000);
    QCOMPARE(finished.at(0).at(0).toBool(), true);

    auto *output = console.findChild<QPlainTextEdit *>("consoleOutput");
    QVERIFY(output);
    QStringList lines = output->toPlainText().split('\n');
    for (QString &line : lines)
        if (line.startsWith("$ "))
            line = "$";
    QCOMPARE(lines, expected);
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

// Cannot fail on Linux, where "Monospace" was already fixed-pitch: it only means
// something on macOS and Windows.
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
