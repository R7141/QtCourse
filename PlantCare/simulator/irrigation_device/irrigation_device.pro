QT += core mqtt network
QT -= gui

CONFIG += console c++11
CONFIG -= app_bundle

TEMPLATE = app
TARGET = plantcare-irrigation-simulator

INCLUDEPATH += . ../../desktop/mqtt

SOURCES += \
    main.cpp \
    irrigationsimulatordevice.cpp \
    ../../desktop/mqtt/mqttmessage.cpp \
    ../../desktop/mqtt/mqttprotocol.cpp

HEADERS += \
    irrigationsimulatordevice.h \
    ../../desktop/mqtt/mqttmessage.h \
    ../../desktop/mqtt/mqttprotocol.h
