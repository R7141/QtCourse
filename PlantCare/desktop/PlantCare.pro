QT += core gui widgets mqtt
CONFIG += c++11

TEMPLATE = app
TARGET = PlantCare

INCLUDEPATH += . ui models mqtt services database

SOURCES += \
    main.cpp \
    ui/mainwindow.cpp \
    mqtt/mqttmessage.cpp \
    mqtt/mqttprotocol.cpp \
    mqtt/mqttclient.cpp \
    models/devicestatusmanager.cpp

HEADERS += \
    ui/mainwindow.h \
    mqtt/mqttmessage.h \
    mqtt/mqttprotocol.h \
    mqtt/mqttclient.h \
    models/devicestate.h \
    models/devicestatusmanager.h
