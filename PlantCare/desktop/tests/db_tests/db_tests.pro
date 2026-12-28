QT += core sql testlib
CONFIG += console c++11 testcase
CONFIG -= app_bundle

TEMPLATE = app
TARGET = plantcare_db_tests

INCLUDEPATH += ../.. ../../database ../../models ../../mqtt

SOURCES += \
    tst_db.cpp \
    ../../database/databasemanager.cpp \
    ../../database/plantrepository.cpp \
    ../../database/thresholdrepository.cpp \
    ../../database/telemetryrepository.cpp \
    ../../database/irrigationrepository.cpp \
    ../../database/alarmrepository.cpp \
    ../../models/plantprofile.cpp \
    ../../models/thresholdconfig.cpp \
    ../../models/telemetryrecord.cpp \
    ../../models/irrigationrecord.cpp \
    ../../models/alarmrecord.cpp \
    ../../mqtt/mqttmessage.cpp

HEADERS += \
    ../../database/databasemanager.h \
    ../../database/plantrepository.h \
    ../../database/thresholdrepository.h \
    ../../database/telemetryrepository.h \
    ../../database/irrigationrepository.h \
    ../../database/alarmrepository.h \
    ../../models/plantprofile.h \
    ../../models/thresholdconfig.h \
    ../../models/telemetryrecord.h \
    ../../models/irrigationrecord.h \
    ../../models/alarmrecord.h \
    ../../models/devicestate.h \
    ../../mqtt/mqttmessage.h
