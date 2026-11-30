#ifndef MASTERVIEW_H
#define MASTERVIEW_H

#include <QWidget>

class LoginPage;
class PatientEditPage;
class PatientPage;
class DepartmentPage;
class DoctorPage;
class WelcomePage;
class QLabel;
class QMenu;
class QAction;
class QStackedWidget;
class QToolButton;

class MasterView : public QWidget
{
    Q_OBJECT

public:
    explicit MasterView(QWidget *parent = nullptr);
    ~MasterView() override = default;

private slots:
    void handleLoginSucceeded(const QString &fullName);
    void handleLogout();
    void handleBack();
    void showWelcome();
    void showPatient();
    void showDepartment();
    void showDoctor();
    void showAddPatient();
    void showEditPatient(int id);
    void handlePatientSaved(int id);

private:
    void buildHeader(QWidget *header);
    void showLogin();
    void showPatientWithSelection(int id);
    void updateMenu();

    QStackedWidget *m_stack = nullptr;
    QWidget *m_header = nullptr;
    QToolButton *m_backButton = nullptr;
    QLabel *m_headerTitle = nullptr;
    QToolButton *m_menuButton = nullptr;
    QMenu *m_menu = nullptr;
    QAction *m_logoutAction = nullptr;

    LoginPage *m_loginPage = nullptr;
    WelcomePage *m_welcomePage = nullptr;
    PatientPage *m_patientPage = nullptr;
    PatientEditPage *m_patientEditPage = nullptr;
    DepartmentPage *m_departmentPage = nullptr;
    DoctorPage *m_doctorPage = nullptr;
    QString m_userName;
};

#endif // MASTERVIEW_H
