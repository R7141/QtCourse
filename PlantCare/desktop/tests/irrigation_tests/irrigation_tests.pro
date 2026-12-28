QT += core sql mqtt network testlib
CONFIG += console c++11 testcase
CONFIG -= app_bundle

TEMPLATE = app
TARGET = plantcare_irrigation_tests

INCLUDEPATH += ../../../simulator/irrigation_device ../../ui ../../models ../../mqtt ../../database ../../services

SOURCES += \
    tst_irrigation.cpp \
    ../../../simulator/irrigation_device/irrigationsimulatordevice.cpp \
    ../../services/irrigationpublisher.cpp \
    ../../services/irrigationcontrolservice.cpp \
    ../../services/autoirrigationpolicy.cpp \
    ../../services/watershortagealarmmonitor.cpp \
    ../../mqtt/mqttmessage.cpp \
    ../../mqtt/mqttprotocol.cpp \
    ../../mqtt/mqttclient.cpp \
    ../../models/devicestatusmanager.cpp \
    ../../models/thresholdconfig.cpp \
    ../../models/irrigationrecord.cpp \
    ../../models/alarmrecord.cpp \
    ../../database/databasemanager.cpp \
    ../../database/irrigationrepository.cpp

HEADERS += \
    ../../../simulator/irrigation_device/irrigationsimulatordevice.h \
    ../../services/irrigationpublisher.h \
    ../../services/irrigationcontrolservice.h \
    ../../services/autoirrigationpolicy.h \
    ../../services/watershortagealarmmonitor.h \
    ../../mqtt/mqttmessage.h \
    ../../mqtt/mqttprotocol.h \
    ../../mqtt/mqttclient.h \
    ../../models/devicestate.h \
    ../../models/devicestatusmanager.h \
    ../../models/thresholdconfig.h \
    ../../models/irrigationrecord.h \
    ../../models/alarmrecord.h \
    ../../database/databasemanager.h \
    ../../database/irrigationrepository.h
