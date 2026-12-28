#ifndef PLANCARE_DATABASE_MANAGER_H
#define PLANCARE_DATABASE_MANAGER_H

#include <QObject>
#include <QSet>
#include <QSqlDatabase>
#include <QString>

class QSqlError;

namespace PlantCare {

// Owns one named SQLite connection, its schema version (PRAGMA user_version)
// and transaction boundaries. All application data access goes through the
// repositories in this directory; UI classes never execute SQL directly.
class DatabaseManager : public QObject
{
    Q_OBJECT
public:
    static const int kSchemaVersion = 3;

    // databasePath: empty means the default per-user application data path.
    // connectionName: empty generates a unique connection name for this object.
    explicit DatabaseManager(const QString &databasePath = QString(),
                             const QString &connectionName = QString(),
                             QObject *parent = nullptr);
    ~DatabaseManager() override;

    static QString defaultDatabaseDirectory();
    static QString defaultDatabasePath();

    bool open(QString *error = nullptr);
    void close();
    bool isOpen() const;
    QString databasePath() const { return m_databasePath; }
    QString connectionName() const { return m_connectionName; }
    int schemaVersion() const { return m_schemaVersion; }
    QSqlDatabase database() const;

    bool beginTransaction(QString *error = nullptr);
    bool commitTransaction(QString *error = nullptr);
    bool rollbackTransaction();
    bool inTransaction() const { return m_inTransaction; }

    // Executes one fixed SQLite statement (never used with user supplied SQL).
    bool executeStatement(const QString &sql, QString *error = nullptr);

    static QString formatSqlError(const QString &context, const QSqlError &error);

private:
    bool ensureDirectory(QString *error);
    bool configureConnection(QString *error);
    bool migrateOrInitialize(QString *error);
    bool migrateToV1(QString *error);
    bool migrateToV2(QString *error);
    bool migrateToV3(QString *error);
    bool validateSchemaV1(QString *error);
    bool validateSchemaV2(QString *error);
    bool validateSchemaV3(QString *error);
    bool readUserVersion(int *version, QString *error);
    bool tableColumns(const QString &table, QSet<QString> *columns, QString *error);
    bool tableIndexes(const QString &table, QSet<QString> *indexes, QString *error);
    void releaseConnection();

    QString m_databasePath;
    QString m_connectionName;
    QSqlDatabase m_db;
    bool m_inTransaction = false;
    int m_schemaVersion = 0;
};

} // namespace PlantCare

#endif // PLANCARE_DATABASE_MANAGER_H
