#ifndef DATABASEMANAGER_H
#define DATABASEMANAGER_H

#include <QSqlDatabase>
#include <QString>

class DatabaseManager
{
public:
    static DatabaseManager &instance();

    bool open(QString *errorMessage = nullptr);
    QSqlDatabase database() const;
    QString databasePath() const;
    QString lastError() const;

    static QString sha256(const QString &text);

private:
    DatabaseManager() = default;
    ~DatabaseManager();
    DatabaseManager(const DatabaseManager &) = delete;
    DatabaseManager &operator=(const DatabaseManager &) = delete;

    bool createTables(QString *errorMessage);
    bool migrateSchema(QString *errorMessage);
    bool seedData(QString *errorMessage);
    bool execute(const QString &sql, QString *errorMessage);
    static QString resolveDatabasePath();

    QSqlDatabase m_db;
    QString m_lastError;
};

#endif // DATABASEMANAGER_H
