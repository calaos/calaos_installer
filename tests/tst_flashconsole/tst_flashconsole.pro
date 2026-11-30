QT += core gui widgets testlib

CONFIG += testcase c++17 console
CONFIG -= app_bundle

TARGET = tst_flashconsole
TEMPLATE = app

INCLUDEPATH += $$PWD/../../src

SOURCES += \
    $$PWD/../../src/DialogFlashConsole.cpp \
    $$PWD/../../src/QAnsiTextEdit.cpp \
    tst_flashconsole.cpp

HEADERS += \
    $$PWD/../../src/DialogFlashConsole.h \
    $$PWD/../../src/QAnsiTextEdit.h

FORMS += $$PWD/../../data/DialogFlashConsole.ui
