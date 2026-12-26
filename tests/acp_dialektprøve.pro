QT += core
QT -= gui

CONFIG += console c++11
CONFIG -= app_bundle

TARGET = acp_dialektprøve

ACP_TEST_DIR = $$_PRO_FILE_PWD_
ACP_SOURCE_DIR = $$ACP_TEST_DIR/../kilder
INCLUDEPATH += $$ACP_SOURCE_DIR

SOURCES += \
    $$ACP_TEST_DIR/acp_dialektprøve.cpp \
    $$ACP_SOURCE_DIR/logfile.cpp \
    $$ACP_SOURCE_DIR/acpframereader.cpp \
    $$ACP_SOURCE_DIR/acpmessage.cpp \
    $$ACP_SOURCE_DIR/agentprocess.cpp \
    $$ACP_SOURCE_DIR/acpprotokol.cpp \
    $$ACP_SOURCE_DIR/acpsession.cpp \
    $$ACP_SOURCE_DIR/acpclient.cpp \
    $$ACP_SOURCE_DIR/acpoptagelse.cpp \
    $$ACP_SOURCE_DIR/conversationmodel.cpp \
    $$ACP_SOURCE_DIR/sessionstore.cpp \
    $$ACP_SOURCE_DIR/toolcallmodel.cpp \
    $$ACP_SOURCE_DIR/permissionmodel.cpp \
    $$ACP_SOURCE_DIR/diffmodel.cpp \
    $$ACP_SOURCE_DIR/configurationmodel.cpp \
    $$ACP_SOURCE_DIR/konfiguration.cpp \
    $$ACP_SOURCE_DIR/terminalpolicy.cpp \
    $$ACP_SOURCE_DIR/hemmelighedsfilter.cpp \
    $$ACP_SOURCE_DIR/selftest.cpp

HEADERS += \
    $$ACP_SOURCE_DIR/logfile.h \
    $$ACP_SOURCE_DIR/acpframereader.h \
    $$ACP_SOURCE_DIR/acpmessage.h \
    $$ACP_SOURCE_DIR/agentprocess.h \
    $$ACP_SOURCE_DIR/acpprotokol.h \
    $$ACP_SOURCE_DIR/acpsession.h \
    $$ACP_SOURCE_DIR/acpclient.h \
    $$ACP_SOURCE_DIR/acpoptagelse.h \
    $$ACP_SOURCE_DIR/conversationmodel.h \
    $$ACP_SOURCE_DIR/sessionstore.h \
    $$ACP_SOURCE_DIR/toolcallmodel.h \
    $$ACP_SOURCE_DIR/permissionmodel.h \
    $$ACP_SOURCE_DIR/diffmodel.h \
    $$ACP_SOURCE_DIR/configurationmodel.h \
    $$ACP_SOURCE_DIR/konfiguration.h \
    $$ACP_SOURCE_DIR/terminalpolicy.h \
    $$ACP_SOURCE_DIR/hemmelighedsfilter.h \
    $$ACP_SOURCE_DIR/selftest.h
