QT += core mqtt network testlib
QT -= gui

CONFIG += console c++11 testcase
CONFIG -= app_bundle

TEMPLATE = app
TARGET = plantcare_unit_tests

INCLUDEPATH += ../.. ../../mqtt ../../models

SOURCES += \
    tst_mqtt.cpp \
    ../../mqtt/mqttmessage.cpp \
    ../../mqtt/mqttprotocol.cpp \
    ../../mqtt/mqttclient.cpp \
    ../../models/devicestatusmanager.cpp

HEADERS += \
    ../../mqtt/mqttmessage.h \
    ../../mqtt/mqttprotocol.h \
    ../../mqtt/mqttclient.h \
    ../../models/devicestate.h \
    ../../models/devicestatusmanager.h
