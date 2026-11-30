-- ============================================================
-- 医院诊疗系统 - SQLite 数据库建表脚本
-- 使用方式：Navicat 新建 SQLite 连接，指向 data/hospital.db，
--           右键连接 -> 运行 SQL 文件 -> 选择本文件。
-- 默认账号：admin / 123456（PASSWORD 字段保存 SHA-256）
--
-- 主键使用 INTEGER PRIMARY KEY（不带 AUTOINCREMENT）：
-- 表为空时编号从 1 开始，避免测试删除后编号一直增大。
-- ============================================================

PRAGMA foreign_keys = ON;

CREATE TABLE IF NOT EXISTS User (
    ID       INTEGER PRIMARY KEY,
    FULLNAME VARCHAR(20) NOT NULL,
    USERNAME VARCHAR(20) NOT NULL UNIQUE,
    PASSWORD VARCHAR(64) NOT NULL
);

CREATE TABLE IF NOT EXISTS Patient (
    ID               INTEGER PRIMARY KEY,
    ID_CARD          VARCHAR(18) NOT NULL UNIQUE,
    NAME             VARCHAR(20) NOT NULL,
    SEX              INTEGER NOT NULL DEFAULT 0,
    DOB              DATE,
    HEIGHT           REAL DEFAULT 0,
    WEIGHT           REAL DEFAULT 0,
    MOBILEPHONE      VARCHAR(11),
    AGE              INTEGER DEFAULT 0,
    CREATEDTIMESTAMP DATETIME DEFAULT (datetime('now', 'localtime'))
);

CREATE TABLE IF NOT EXISTS Department (
    ID   INTEGER PRIMARY KEY,
    NAME VARCHAR(20) NOT NULL UNIQUE
);

CREATE TABLE IF NOT EXISTS Doctor (
    ID            INTEGER PRIMARY KEY,
    EMPLOYEENO    VARCHAR(20) NOT NULL UNIQUE,
    NAME          VARCHAR(20) NOT NULL,
    DEPARTMENT_ID INTEGER,
    SEX           INTEGER NOT NULL DEFAULT 0,
    AGE           INTEGER DEFAULT 0,
    FOREIGN KEY (DEPARTMENT_ID) REFERENCES Department(ID) ON DELETE RESTRICT
);

CREATE TABLE IF NOT EXISTS History (
    ID        INTEGER PRIMARY KEY,
    USER_ID   INTEGER,
    EVENT     VARCHAR(100),
    TIMESTAMP DATETIME DEFAULT (datetime('now', 'localtime')),
    FOREIGN KEY (USER_ID) REFERENCES User(ID) ON DELETE RESTRICT
);

CREATE INDEX IF NOT EXISTS idx_patient_name ON Patient(NAME);
CREATE INDEX IF NOT EXISTS idx_patient_mobile ON Patient(MOBILEPHONE);
CREATE INDEX IF NOT EXISTS idx_doctor_department ON Doctor(DEPARTMENT_ID);

-- 默认管理员账号
INSERT OR IGNORE INTO User (ID, FULLNAME, USERNAME, PASSWORD)
VALUES (1, '系统管理员', 'admin',
        '8d969eef6ecad3c29a3a629280e686cf0c3f5d5a86aff3ca12020c923adc6c92');

-- 示例患者数据
INSERT OR IGNORE INTO Patient
(ID, ID_CARD, NAME, SEX, DOB, HEIGHT, WEIGHT, MOBILEPHONE, AGE) VALUES
(1, '441900198503120011', '张伟', 0, '1985-03-12', 175.0, 70.5, '13800138001', 41),
(2, '441900199207080022', '李娜', 1, '1992-07-08', 162.0, 52.0, '13900139002', 34),
(3, '441900197811300033', '王强', 0, '1978-11-30', 170.0, 78.0, '13700137003', 47),
(4, '441900200105190044', '陈静', 1, '2001-05-19', 165.0, 55.5, '13600136004', 25),
(5, '441900196909020055', '刘洋', 0, '1969-09-02', 168.0, 65.0, '13500135005', 57),
(6, '441900199812250066', '赵敏', 1, '1998-12-25', 158.0, 48.0, '13400134006', 27),
(7, '441900199002140077', '孙磊', 0, '1990-02-14', 180.0, 82.0, '13300133007', 36),
(8, '441900200506060088', '周婷', 1, '2005-06-06', 160.0, 50.0, '13200132008', 21);

-- 示例科室
INSERT OR IGNORE INTO Department (ID, NAME) VALUES
(1, '内科'),
(2, '外科'),
(3, '儿科'),
(4, '骨科');

-- 示例医生
INSERT OR IGNORE INTO Doctor
(ID, EMPLOYEENO, NAME, DEPARTMENT_ID, SEX, AGE) VALUES
(1, 'EMP001', '张明', 1, 0, 45),
(2, 'EMP002', '李华', 2, 1, 38),
(3, 'EMP003', '王芳', 3, 1, 34),
(4, 'EMP004', '赵强', 4, 0, 50),
(5, 'EMP005', '陈静', 1, 1, 29),
(6, 'EMP006', '刘伟', 2, 0, 42);
