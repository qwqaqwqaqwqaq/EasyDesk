QT += core network testlib
QT -= gui
CONFIG += c++17 console testcase
CONFIG -= app_bundle

TARGET = test_easydesk
TEMPLATE = app

INCLUDEPATH += ../overlay/app/easydesk

SOURCES += \
    test_easydesk.cpp \
    ../overlay/app/easydesk/authderivation.cpp \
    ../overlay/app/easydesk/easytierpeerparser.cpp \
    ../overlay/app/easydesk/easytierdevicemodel.cpp

HEADERS += \
    ../overlay/app/easydesk/authderivation.h \
    ../overlay/app/easydesk/easytierdevice.h \
    ../overlay/app/easydesk/easytierpeerparser.h \
    ../overlay/app/easydesk/easytierdevicemodel.h

unix: LIBS += -lcrypto
win32: LIBS += -llibcrypto
