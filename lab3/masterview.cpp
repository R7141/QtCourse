#include "masterview.h"

#include "appinfo.h"
#include "view/loginpage.h"
#include "view/departmentpage.h"
#include "view/doctorpage.h"
#include "view/patienteditpage.h"
#include "view/patientpage.h"
#include "view/welcomepage.h"

#include <QAction>
#include <QApplication>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QRect>
#include <QScreen>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

MasterView::MasterView(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("masterView"));
    setWindowTitle(AppInfo::ApplicationTitle);
    resize(1100, 720);
    setMinimumSize(960, 620);

    const QRect available = QGuiApplication::primaryScreen()->availableGeometry();
    move(available.center() - rect().center());

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_header = new QWidget(this);
    m_header->setObjectName(QStringLiteral("headerBar"));
    m_header->setAttribute(Qt::WA_StyledBackground, true);
    buildHeader(m_header);
    layout->addWidget(m_header);

    m_stack = new QStackedWidget(this);
    layout->addWidget(m_stack, 1);

    m_loginPage = new LoginPage(this);
    m_welcomePage = new WelcomePage(this);
    m_patientPage = new PatientPage(this);
    m_patientEditPage = new PatientEditPage(m_patientPage->model(), this);
    m_departmentPage = new DepartmentPage(this);
    m_doctorPage = new DoctorPage(this);

    m_stack->addWidget(m_loginPage);
    m_stack->addWidget(m_welcomePage);
    m_stack->addWidget(m_patientPage);
    m_stack->addWidget(m_patientEditPage);
    m_stack->addWidget(m_departmentPage);
    m_stack->addWidget(m_doctorPage);

    connect(m_loginPage, &LoginPage::loginSucceeded,
            this, &MasterView::handleLoginSucceeded);
    connect(m_welcomePage, &WelcomePage::departmentRequested,
            this, &MasterView::showDepartment);
    connect(m_welcomePage, &WelcomePage::doctorRequested,
            this, &MasterView::showDoctor);
    connect(m_welcomePage, &WelcomePage::patientRequested,
            this, &MasterView::showPatient);
    connect(m_patientPage, &PatientPage::addRequested,
            this, &MasterView::showAddPatient);
    connect(m_patientPage, &PatientPage::editRequested,
            this, &MasterView::showEditPatient);
    connect(m_patientEditPage, &PatientEditPage::saved,
            this, &MasterView::handlePatientSaved);
    connect(m_patientEditPage, &PatientEditPage::cancelled,
            this, &MasterView::showPatient);
    connect(m_backButton, &QToolButton::clicked, this, &MasterView::handleBack);

    showLogin();
}

void MasterView::buildHeader(QWidget *header)
{
    header->setFixedHeight(60);

    auto *layout = new QHBoxLayout(header);
    layout->setContentsMargins(12, 0, 12, 0);
    layout->setSpacing(8);

    m_backButton = new QToolButton(header);
    m_backButton->setObjectName(QStringLiteral("backButton"));
    m_backButton->setText(QStringLiteral("←"));
    m_backButton->setCursor(Qt::PointingHandCursor);
    m_backButton->setFixedSize(40, 40);
    m_backButton->setToolTip(QStringLiteral("返回"));
    m_backButton->setVisible(false);
    layout->addWidget(m_backButton);
    layout->addStretch(1);

    m_headerTitle = new QLabel(QStringLiteral("登录"), header);
    m_headerTitle->setObjectName(QStringLiteral("headerTitle"));
    m_headerTitle->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_headerTitle);
    layout->addStretch(1);

    m_menuButton = new QToolButton(header);
    m_menuButton->setObjectName(QStringLiteral("menuButton"));
    m_menuButton->setText(QStringLiteral("☰"));
    m_menuButton->setCursor(Qt::PointingHandCursor);
    m_menuButton->setFixedSize(40, 40);
    m_menuButton->setPopupMode(QToolButton::InstantPopup);
    layout->addWidget(m_menuButton);

    m_menu = new QMenu(this);
    m_logoutAction = m_menu->addAction(QStringLiteral("退出登录"));
    m_logoutAction->setVisible(false);
    m_menu->addSeparator();
    auto *quitAction = m_menu->addAction(QStringLiteral("退出程序"));
    m_menuButton->setMenu(m_menu);

    connect(m_logoutAction, &QAction::triggered, this, &MasterView::handleLogout);
    connect(quitAction, &QAction::triggered, qApp, &QApplication::quit);
}

void MasterView::handleLoginSucceeded(const QString &fullName)
{
    m_userName = fullName;
    updateMenu();
    showWelcome();
}

void MasterView::updateMenu()
{
    m_logoutAction->setVisible(!m_userName.isEmpty());
    m_menuButton->setToolTip(m_userName.isEmpty()
                                 ? QStringLiteral("菜单")
                                 : QStringLiteral("菜单（当前用户：%1）").arg(m_userName));
}

void MasterView::showLogin()
{
    m_loginPage->reset();
    m_userName.clear();
    updateMenu();
    m_headerTitle->setText(QStringLiteral("登录"));
    m_backButton->setVisible(true);
    m_backButton->setEnabled(false);
    m_stack->setCurrentWidget(m_loginPage);
}

void MasterView::showWelcome()
{
    m_headerTitle->setText(QStringLiteral("欢迎"));
    m_backButton->setVisible(true);
    m_backButton->setEnabled(true);
    m_stack->setCurrentWidget(m_welcomePage);
}

void MasterView::showPatient()
{
    showPatientWithSelection(-1);
}

void MasterView::showDepartment()
{
    m_headerTitle->setText(QStringLiteral("科室管理"));
    m_backButton->setVisible(true);
    m_backButton->setEnabled(true);
    m_departmentPage->refresh();
    m_stack->setCurrentWidget(m_departmentPage);
}

void MasterView::showDoctor()
{
    m_headerTitle->setText(QStringLiteral("医生管理"));
    m_backButton->setVisible(true);
    m_backButton->setEnabled(true);
    m_doctorPage->refresh();
    m_stack->setCurrentWidget(m_doctorPage);
}

void MasterView::showPatientWithSelection(int id)
{
    m_headerTitle->setText(QStringLiteral("患者管理"));
    m_backButton->setVisible(true);
    m_patientPage->refresh();
    if (id >= 0) {
        m_patientPage->selectPatientById(id);
    }
    m_stack->setCurrentWidget(m_patientPage);
}

void MasterView::showAddPatient()
{
    m_headerTitle->setText(QStringLiteral("新增患者信息"));
    m_backButton->setVisible(true);
    m_patientEditPage->beginAdd();
    m_stack->setCurrentWidget(m_patientEditPage);
}

void MasterView::showEditPatient(int id)
{
    const QSqlRecord record = m_patientPage->patientRecord(id);
    if (record.isEmpty()) {
        showPatient();
        return;
    }
    m_headerTitle->setText(QStringLiteral("编辑患者信息"));
    m_backButton->setVisible(true);
    m_patientEditPage->beginEdit(record);
    m_stack->setCurrentWidget(m_patientEditPage);
}

void MasterView::handlePatientSaved(int id)
{
    showPatientWithSelection(id);
}

void MasterView::handleBack()
{
    if (m_stack->currentWidget() == m_welcomePage) {
        handleLogout();
    } else if (m_stack->currentWidget() == m_patientEditPage) {
        showPatient();
    } else if (m_stack->currentWidget() == m_patientPage
               || m_stack->currentWidget() == m_departmentPage
               || m_stack->currentWidget() == m_doctorPage) {
        showWelcome();
    }
}

void MasterView::handleLogout()
{
    const auto answer = QMessageBox::question(
        this, QStringLiteral("退出登录"),
        QStringLiteral("确定要退出当前账号吗？"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer == QMessageBox::Yes) {
        showLogin();
    }
}
