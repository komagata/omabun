QT = core testlib
CONFIG += c++17 testcase console
TARGET = backend_tests
TEMPLATE = app
INCLUDEPATH += ../src
HEADERS += ../src/backend.h
SOURCES += backend_tests.cpp ../src/backend.cpp
