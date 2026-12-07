#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>

namespace Ui {
class MainWindow;
}

class ChatServer;
class QLabel;
class QPushButton;
class QTextEdit;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void toggleServer();
    void appendLog(const QString &message);
    void updateServerState(bool running);
    void updateClientCount(int count);

private:
    void buildUi();

    Ui::MainWindow *ui;
    ChatServer *m_server = nullptr;
    QTextEdit *m_logEdit = nullptr;
    QPushButton *m_toggleButton = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_countLabel = nullptr;
};

#endif // MAINWINDOW_H
