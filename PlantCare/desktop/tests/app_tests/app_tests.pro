QT += core gui widgets mqtt network sql testlib
CONFIG += console c++11 testcase
CONFIG -= app_bundle

TEMPLATE = app
TARGET = plantcare_app_tests

INCLUDEPATH += ../.. ../../ui ../../models ../../mqtt ../../database ../../services

SOURCES += \
    tst_app.cpp \
    ../../ui/mainwindow.cpp \
    ../../ui/uiscale.cpp \
    ../../ui/homepage.cpp \
    ../../ui/environmentpage.cpp \
    ../../ui/irrigationpage.cpp \
    ../../ui/devicepage.cpp \
    ../../ui/plantpage.cpp \
    ../../ui/planteditordialog.cpp \
    ../../ui/settingspage.cpp \
    ../../services/irrigationpublisher.cpp \
    ../../services/irrigationcontrolservice.cpp \
    ../../services/autoirrigationpolicy.cpp \
    ../../services/watershortagealarmmonitor.cpp \
    ../../mqtt/mqttmessage.cpp \
    ../../mqtt/mqttprotocol.cpp \
    ../../mqtt/mqttclient.cpp \
    ../../models/devicestatusmanager.cpp \
    ../../models/plantprofile.cpp \
    ../../models/plantprofilemodel.cpp \
    ../../models/thresholdconfig.cpp \
    ../../models/telemetryrecord.cpp \
    ../../models/irrigationrecord.cpp \
    ../../models/alarmrecord.cpp \
    ../../database/databasemanager.cpp \
    ../../database/plantrepository.cpp \
    ../../database/thresholdrepository.cpp \
    ../../database/telemetryrepository.cpp \
    ../../database/irrigationrepository.cpp \
    ../../database/alarmrepository.cpp

HEADERS += \
    ../../ui/mainwindow.h \
    ../../ui/uiscale.h \
    ../../ui/displayutils.h \
    ../../ui/homepage.h \
    ../../ui/environmentpage.h \
    ../../ui/irrigationpage.h \
    ../../ui/devicepage.h \
    ../../ui/plantpage.h \
    ../../ui/planteditordialog.h \
    ../../ui/settingspage.h \
    ../../services/irrigationpublisher.h \
    ../../services/irrigationcontrolservice.h \
    ../../services/autoirrigationpolicy.h \
    ../../services/watershortagealarmmonitor.h \
    ../../mqtt/mqttmessage.h \
    ../../mqtt/mqttprotocol.h \
    ../../mqtt/mqttclient.h \
    ../../models/devicestate.h \
    ../../models/devicestatusmanager.h \
    ../../models/plantprofile.h \
    ../../models/plantprofilemodel.h \
    ../../models/thresholdconfig.h \
    ../../models/telemetryrecord.h \
    ../../models/irrigationrecord.h \
    ../../models/alarmrecord.h \
    ../../database/databasemanager.h \
    ../../database/plantrepository.h \
    ../../database/thresholdrepository.h \
    ../../database/telemetryrepository.h \
    ../../database/irrigationrepository.h \
    ../../database/alarmrepository.h
