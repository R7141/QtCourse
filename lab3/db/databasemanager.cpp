#include "databasemanager.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDate>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
#include <QVector>

namespace {
const char *kConnectionName = "hospital_connection";
}

DatabaseManager &DatabaseManager::instance()
{
    static DatabaseManager manager;
    return manager;
}

DatabaseManager::~DatabaseManager()
{
    if (m_db.isValid()) {
        m_db.close();
    }
    m_db = QSqlDatabase();
    if (QSqlDatabase::contains(QString::fromLatin1(kConnectionName))) {
        QSqlDatabase::removeDatabase(QString::fromLatin1(kConnectionName));
    }
}

QString DatabaseManager::resolveDatabasePath()
{
    const QByteArray envPath = qgetenv("HOSPITAL_DB");
    if (!envPath.isEmpty()) {
        return QString::fromLocal8Bit(envPath);
    }

    const QDir appDir(QCoreApplication::applicationDirPath());

    // 开发阶段 exe 位于 <项目>/build/<kit>/ 下，向上查找 lab3.pro，
    // 保证程序与 Navicat 打开的是同一个数据库文件。
    for (int level = 1; level <= 3; ++level) {
        QDir probe(appDir);
        bool moved = true;
        for (int i = 0; i < level && moved; ++i) {
            moved = probe.cdUp();
        }
        if (moved && QFileInfo::exists(probe.filePath(QStringLiteral("lab3.pro")))) {
            return probe.filePath(QStringLiteral("data/hospital.db"));
        }
    }

    // 发布运行时：数据库放在可执行文件同级的 data 目录。
    return appDir.filePath(QStringLiteral("data/hospital.db"));
}

bool DatabaseManager::open(QString *errorMessage)
{
    if (m_db.isOpen()) {
        return true;
    }

    const QString path = resolveDatabasePath();
    QDir().mkpath(QFileInfo(path).absolutePath());

    if (QSqlDatabase::contains(QString::fromLatin1(kConnectionName))) {
        m_db = QSqlDatabase::database(QString::fromLatin1(kConnectionName));
    } else {
        m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                         QString::fromLatin1(kConnectionName));
    }
    m_db.setDatabaseName(path);

    if (!m_db.open()) {
        m_lastError = QStringLiteral("无法打开数据库：%1\n%2")
                          .arg(path, m_db.lastError().text());
        if (errorMessage) {
            *errorMessage = m_lastError;
        }
        return false;
    }

    QSqlQuery pragma(m_db);
    pragma.exec(QStringLiteral("PRAGMA foreign_keys = ON"));

    if (!createTables(errorMessage) || !migrateSchema(errorMessage)
        || !seedData(errorMessage)) {
        m_db.close();
        return false;
    }

    qInfo() << "SQLite database ready at" << path;
    return true;
}

QSqlDatabase DatabaseManager::database() const
{
    return m_db;
}

QString DatabaseManager::databasePath() const
{
    return m_db.isValid() ? m_db.databaseName() : resolveDatabasePath();
}

QString DatabaseManager::lastError() const
{
    return m_lastError;
}

QString DatabaseManager::sha256(const QString &text)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256).toHex());
}

bool DatabaseManager::execute(const QString &sql, QString *errorMessage)
{
    QSqlQuery query(m_db);
    if (query.exec(sql)) {
        return true;
    }

    m_lastError = QStringLiteral("执行 SQL 失败：%1\n%2")
                      .arg(sql, query.lastError().text());
    if (errorMessage) {
        *errorMessage = m_lastError;
    }
    return false;
}

bool DatabaseManager::createTables(QString *errorMessage)
{
    const QVector<QString> statements = {
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS User ("
            "  ID INTEGER PRIMARY KEY,"
            "  FULLNAME VARCHAR(20) NOT NULL,"
            "  USERNAME VARCHAR(20) NOT NULL UNIQUE,"
            "  PASSWORD VARCHAR(64) NOT NULL"
            ")"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS Patient ("
            "  ID INTEGER PRIMARY KEY,"
            "  ID_CARD VARCHAR(18) NOT NULL UNIQUE,"
            "  NAME VARCHAR(20) NOT NULL,"
            "  SEX INTEGER NOT NULL DEFAULT 0,"
            "  DOB DATE,"
            "  HEIGHT REAL DEFAULT 0,"
            "  WEIGHT REAL DEFAULT 0,"
            "  MOBILEPHONE VARCHAR(11),"
            "  AGE INTEGER DEFAULT 0,"
            "  CREATEDTIMESTAMP DATETIME DEFAULT (datetime('now','localtime'))"
            ")"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS Department ("
            "  ID INTEGER PRIMARY KEY,"
            "  NAME VARCHAR(20) NOT NULL UNIQUE"
            ")"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS Doctor ("
            "  ID INTEGER PRIMARY KEY,"
            "  EMPLOYEENO VARCHAR(20) NOT NULL UNIQUE,"
            "  NAME VARCHAR(20) NOT NULL,"
            "  DEPARTMENT_ID INTEGER,"
            "  SEX INTEGER NOT NULL DEFAULT 0,"
            "  AGE INTEGER DEFAULT 0,"
            "  FOREIGN KEY (DEPARTMENT_ID) REFERENCES Department(ID) ON DELETE RESTRICT"
            ")"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS History ("
            "  ID INTEGER PRIMARY KEY,"
            "  USER_ID INTEGER,"
            "  EVENT VARCHAR(100),"
            "  TIMESTAMP DATETIME DEFAULT (datetime('now','localtime')),"
            "  FOREIGN KEY (USER_ID) REFERENCES User(ID) ON DELETE RESTRICT"
            ")"),
        QStringLiteral(
            "CREATE INDEX IF NOT EXISTS idx_patient_name ON Patient(NAME)"),
        QStringLiteral(
            "CREATE INDEX IF NOT EXISTS idx_patient_mobile ON Patient(MOBILEPHONE)"),
        QStringLiteral(
            "CREATE INDEX IF NOT EXISTS idx_doctor_department ON Doctor(DEPARTMENT_ID)")
    };

    for (const QString &sql : statements) {
        if (!execute(sql, errorMessage)) {
            return false;
        }
    }
    return true;
}

bool DatabaseManager::migrateSchema(QString *errorMessage)
{
    const auto hasColumn = [this](const QString &table, const QString &column,
                                  bool *exists) -> bool {
        QSqlQuery query(m_db);
        if (!query.exec(QStringLiteral("PRAGMA table_info(%1)").arg(table))) {
            m_lastError = QStringLiteral("读取表结构失败：%1")
                              .arg(query.lastError().text());
            return false;
        }
        *exists = false;
        while (query.next()) {
            if (query.value(1).toString() == column) {
                *exists = true;
                break;
            }
        }
        return true;
    };

    bool sexExists = false;
    bool ageExists = false;
    if (!hasColumn(QStringLiteral("Doctor"), QStringLiteral("SEX"), &sexExists)
        || !hasColumn(QStringLiteral("Doctor"), QStringLiteral("AGE"), &ageExists)) {
        if (errorMessage) {
            *errorMessage = m_lastError;
        }
        return false;
    }

    if (!sexExists
        && !execute(QStringLiteral(
                        "ALTER TABLE Doctor ADD COLUMN SEX INTEGER NOT NULL DEFAULT 0"),
                    errorMessage)) {
        return false;
    }
    if (!ageExists
        && !execute(QStringLiteral("ALTER TABLE Doctor ADD COLUMN AGE INTEGER DEFAULT 0"),
                    errorMessage)) {
        return false;
    }

    if (!sexExists || !ageExists) {
        struct SampleDoctor {
            const char *employeeNo;
            int sex;
            int age;
        };
        const QVector<SampleDoctor> samples = {
            {"EMP001", 0, 45},
            {"EMP002", 1, 38},
            {"EMP003", 1, 34},
            {"EMP004", 0, 50},
            {"EMP005", 1, 29},
            {"EMP006", 0, 42}
        };
        for (const SampleDoctor &sample : samples) {
            QSqlQuery update(m_db);
            update.prepare(QStringLiteral(
                "UPDATE Doctor SET SEX = ?, AGE = ? "
                "WHERE EMPLOYEENO = ? AND AGE = 0"));
            update.addBindValue(sample.sex);
            update.addBindValue(sample.age);
            update.addBindValue(QString::fromLatin1(sample.employeeNo));
            if (!update.exec()) {
                m_lastError = QStringLiteral("迁移医生性别年龄失败：%1")
                                  .arg(update.lastError().text());
                if (errorMessage) {
                    *errorMessage = m_lastError;
                }
                return false;
            }
        }
    }

    return true;
}

bool DatabaseManager::seedData(QString *errorMessage)
{
    const auto readCount = [this](const QString &table, int *count) -> bool {
        QSqlQuery query(m_db);
        if (!query.exec(QStringLiteral("SELECT COUNT(*) FROM %1").arg(table))
            || !query.next()) {
            m_lastError = QStringLiteral("检查 %1 数据失败：%2")
                              .arg(table, query.lastError().text());
            return false;
        }
        *count = query.value(0).toInt();
        return true;
    };

    int userCount = 0;
    int patientCount = 0;
    int departmentCount = 0;
    int doctorCount = 0;
    if (!readCount(QStringLiteral("User"), &userCount)
        || !readCount(QStringLiteral("Patient"), &patientCount)
        || !readCount(QStringLiteral("Department"), &departmentCount)
        || !readCount(QStringLiteral("Doctor"), &doctorCount)) {
        if (errorMessage) {
            *errorMessage = m_lastError;
        }
        return false;
    }

    if (userCount > 0 && patientCount > 0 && departmentCount > 0 && doctorCount > 0) {
        return true;
    }

    if (!m_db.transaction()) {
        m_lastError = QStringLiteral("启动数据库事务失败：%1").arg(m_db.lastError().text());
        if (errorMessage) {
            *errorMessage = m_lastError;
        }
        return false;
    }

    const auto fail = [this, errorMessage](const QString &message) {
        m_db.rollback();
        m_lastError = message;
        if (errorMessage) {
            *errorMessage = m_lastError;
        }
        return false;
    };

    if (userCount == 0) {
        QSqlQuery insert(m_db);
        insert.prepare(QStringLiteral(
            "INSERT INTO User (ID, FULLNAME, USERNAME, PASSWORD) VALUES (1, ?, ?, ?)"));
        insert.addBindValue(QStringLiteral("系统管理员"));
        insert.addBindValue(QStringLiteral("admin"));
        insert.addBindValue(sha256(QStringLiteral("123456")));
        if (!insert.exec()) {
            return fail(QStringLiteral("初始化管理员账号失败：%1")
                            .arg(insert.lastError().text()));
        }
    }

    if (patientCount == 0) {
        struct SeedRow {
            int id;
            const char *idCard;
            const char *name;
            int sex;
            const char *dob;
            double height;
            double weight;
            const char *mobile;
            int age;
        };

        const QVector<SeedRow> rows = {
            {1, "441900198503120011", "张伟", 0, "1985-03-12", 175.0, 70.5, "13800138001", 41},
            {2, "441900199207080022", "李娜", 1, "1992-07-08", 162.0, 52.0, "13900139002", 34},
            {3, "441900197811300033", "王强", 0, "1978-11-30", 170.0, 78.0, "13700137003", 47},
            {4, "441900200105190044", "陈静", 1, "2001-05-19", 165.0, 55.5, "13600136004", 25},
            {5, "441900196909020055", "刘洋", 0, "1969-09-02", 168.0, 65.0, "13500135005", 57},
            {6, "441900199812250066", "赵敏", 1, "1998-12-25", 158.0, 48.0, "13400134006", 27},
            {7, "441900199002140077", "孙磊", 0, "1990-02-14", 180.0, 82.0, "13300133007", 36},
            {8, "441900200506060088", "周婷", 1, "2005-06-06", 160.0, 50.0, "13200132008", 21}
        };

        QSqlQuery insert(m_db);
        insert.prepare(QStringLiteral(
            "INSERT INTO Patient (ID, ID_CARD, NAME, SEX, DOB, HEIGHT, WEIGHT, "
            "MOBILEPHONE, AGE) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)"));
        for (const SeedRow &row : rows) {
            insert.addBindValue(row.id);
            insert.addBindValue(QString::fromLatin1(row.idCard));
            insert.addBindValue(QString::fromUtf8(row.name));
            insert.addBindValue(row.sex);
            insert.addBindValue(QString::fromLatin1(row.dob));
            insert.addBindValue(row.height);
            insert.addBindValue(row.weight);
            insert.addBindValue(QString::fromLatin1(row.mobile));
            insert.addBindValue(row.age);
            if (!insert.exec()) {
                return fail(QStringLiteral("初始化患者数据失败：%1")
                                .arg(insert.lastError().text()));
            }
        }
    }

    if (departmentCount == 0) {
        const QVector<QString> names = {
            QStringLiteral("内科"), QStringLiteral("外科"),
            QStringLiteral("儿科"), QStringLiteral("骨科")
        };
        QSqlQuery insert(m_db);
        insert.prepare(QStringLiteral(
            "INSERT INTO Department (ID, NAME) VALUES (?, ?)"));
        for (int i = 0; i < names.size(); ++i) {
            insert.addBindValue(i + 1);
            insert.addBindValue(names.at(i));
            if (!insert.exec()) {
                return fail(QStringLiteral("初始化科室数据失败：%1")
                                .arg(insert.lastError().text()));
            }
        }
    }

    if (doctorCount == 0) {
        struct DoctorSeed {
            int id;
            const char *employeeNo;
            const char *name;
            int departmentId;
            int sex;
            int age;
        };
        const QVector<DoctorSeed> doctors = {
            {1, "EMP001", "张明", 1, 0, 45},
            {2, "EMP002", "李华", 2, 1, 38},
            {3, "EMP003", "王芳", 3, 1, 34},
            {4, "EMP004", "赵强", 4, 0, 50},
            {5, "EMP005", "陈静", 1, 1, 29},
            {6, "EMP006", "刘伟", 2, 0, 42}
        };
        QSqlQuery insert(m_db);
        insert.prepare(QStringLiteral(
            "INSERT INTO Doctor (ID, EMPLOYEENO, NAME, DEPARTMENT_ID, SEX, AGE) "
            "VALUES (?, ?, ?, ?, ?, ?)"));
        for (const DoctorSeed &doctor : doctors) {
            insert.addBindValue(doctor.id);
            insert.addBindValue(QString::fromLatin1(doctor.employeeNo));
            insert.addBindValue(QString::fromUtf8(doctor.name));
            insert.addBindValue(doctor.departmentId);
            insert.addBindValue(doctor.sex);
            insert.addBindValue(doctor.age);
            if (!insert.exec()) {
                return fail(QStringLiteral("初始化医生数据失败：%1")
                                .arg(insert.lastError().text()));
            }
        }
    }

    if (!m_db.commit()) {
        m_db.rollback();
        m_lastError = QStringLiteral("提交初始数据失败：%1").arg(m_db.lastError().text());
        if (errorMessage) {
            *errorMessage = m_lastError;
        }
        return false;
    }
    return true;
}
