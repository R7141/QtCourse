QT += widgets network

CONFIG += c++17

INCLUDEPATH += ../common

SOURCES += \
    main.cpp \
    mainwindow.cpp \
    chatserver.cpp \
    clienttask.cpp \
    clientworker.cpp

HEADERS += \
    mainwindow.h \
    chatserver.h \
    clienttask.h \
    clientworker.h

FORMS += \
    mainwindow.ui

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target
