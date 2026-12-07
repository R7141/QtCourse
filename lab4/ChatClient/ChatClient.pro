QT += widgets network

CONFIG += c++17

INCLUDEPATH += ../common

SOURCES += \
    main.cpp \
    mainwindow.cpp \
    chatclient.cpp

HEADERS += \
    mainwindow.h \
    chatclient.h

FORMS += \
    mainwindow.ui

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target
