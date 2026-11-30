QT += widgets sql

CONFIG += c++17

# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    main.cpp \
    masterview.cpp \
    db/databasemanager.cpp \
    model/patientmodel.cpp \
    model/patientfilterproxy.cpp \
    model/departmentmodel.cpp \
    model/doctormodel.cpp \
    delegate/sexdelegate.cpp \
    view/loginpage.cpp \
    view/welcomepage.cpp \
    view/patientpage.cpp \
    view/patienteditpage.cpp \
    view/departmentpage.cpp \
    view/doctorpage.cpp \
    view/departmentdialog.cpp \
    view/doctordialog.cpp \
    view/registerdialog.cpp

HEADERS += \
    appinfo.h \
    masterview.h \
    db/databasemanager.h \
    model/patientmodel.h \
    model/patientfilterproxy.h \
    model/departmentmodel.h \
    model/doctormodel.h \
    delegate/sexdelegate.h \
    view/loginpage.h \
    view/welcomepage.h \
    view/patientpage.h \
    view/patienteditpage.h \
    view/departmentpage.h \
    view/doctorpage.h \
    view/departmentdialog.h \
    view/doctordialog.h \
    view/registerdialog.h

FORMS += \
    view/loginpage.ui \
    view/welcomepage.ui \
    view/patientpage.ui \
    view/patienteditpage.ui \
    view/departmentpage.ui \
    view/doctorpage.ui \
    view/departmentdialog.ui \
    view/doctordialog.ui \
    view/registerdialog.ui

RESOURCES += \
    resources.qrc

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target
