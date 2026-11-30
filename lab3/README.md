# 实验 3：Qt SQL 数据库模块与 View/Model 的使用

医院诊疗系统患者信息管理应用（Qt Widgets + SQLite）。

## 环境

- Qt 5.15.2 MinGW 64-bit（代码同时兼容 Qt 6）
- SQLite（Qt 自带 `QSQLITE` 驱动，无需安装数据库服务）
- Qt Creator，或命令行 `qmake + mingw32-make`

## 运行

1. 用 Qt Creator 打开 `lab3.pro`，选择 `Desktop Qt 5.15.2 MinGW 64-bit` 构建并运行。
2. 默认管理员账号：`admin / 123456`。
3. 首次启动自动创建数据库 `data/hospital.db`，并写入 8 条示例患者数据。

命令行构建（PowerShell / CMD）：

```bat
set PATH=A:\QT\5.15.2\mingw81_64\bin;A:\QT\Tools\mingw810_64\bin;%PATH%
cd /d A:\QtCourse\lab3
mkdir build\cli
cd build\cli
qmake ..\..\lab3.pro
mingw32-make -j8
release\lab3.exe
```

数据库路径按以下顺序确定：

1. 环境变量 `HOSPITAL_DB`；
2. 开发目录 `<项目>/data/hospital.db`；
3. 发布运行时为 `<exe 同级>/data/hospital.db`。

## 数据库设计

表结构见 `data/init.sql`，包含：

- `User(ID, FULLNAME, USERNAME, PASSWORD)`：密码保存 SHA-256；
- `Patient(ID, ID_CARD, NAME, SEX, DOB, HEIGHT, WEIGHT, MOBILEPHONE, AGE, CREATEDTIMESTAMP)`；
- `Department(ID, NAME)`：科室；
- `Doctor(ID, EMPLOYEENO, NAME, DEPARTMENT_ID, SEX, AGE)`：外键关联科室；
- `History(ID, USER_ID, EVENT, TIMESTAMP)`：仅建表用于 ER 图/后续扩展；
- 身份证号唯一索引、姓名和手机号普通索引。
- 主键统一使用 `INTEGER PRIMARY KEY`，不带 `AUTOINCREMENT`，空表时编号从 1 开始。
- 旧数据库启动时会自动给 `Doctor` 补 `SEX`、`AGE` 两列。

Navicat 查看/建表步骤：

1. 新建 SQLite 连接，数据库文件选择 `A:\QtCourse\lab3\data\hospital.db`；
2. 若文件不存在，先在 Navicat 中新建该 SQLite 数据库；
3. 右键连接 → 运行 SQL 文件 → 选择 `data/init.sql`；
4. 展开 `main → 表`，应看到 `User`、`Patient`、`Department`、`Doctor`、`History`；
5. 右键 `Patient` → 设计表，即可截图表结构；
6. 需要 ER 图时使用 Navicat 的“模型 → 逆向工程”，勾选 5 张表。

## 功能

- 登录校验：空输入、用户名不存在、密码错误分别提示；
- 注册：姓名、用户名、密码、确认密码，校验用户名唯一后写入 `User` 表；
- 顶部栏：左侧返回、标题居中、右侧菜单（退出登录 / 退出程序）；
- `QStackedWidget` 页面切换：登录页 / 首页 / 患者管理 / 编辑患者 /
  科室管理 / 医生管理；
- 首页三个等大方块按钮：科室管理、医生管理、患者管理，均可进入对应页面；
- 科室管理：列表、查询、新增、修改、删除；科室重名拦截；
  科室下有医生时禁止删除；“医生”列显示该科室下的医生姓名；
- 医生管理：列表显示科室、性别、年龄，按姓名/工号/科室查询；
  新增/修改可选择性别、填写年龄、选择科室，工号唯一校验；删除二次确认；
- 患者列表：`QSqlTableModel` + `QSortFilterProxyModel` 显示和排序，
  进入页面显示全部患者；隐藏“创建时间”列；
- 查询：按姓名、身份证号、手机号模糊匹配，无结果时在表格中央提示；
- 新增 / 修改：独立编辑页面，必填校验、身份证 18 位与唯一性校验、
  手机号格式校验、出生日期不能晚于今天、年龄自动计算；
- 删除：二次确认，删除后重新查询并刷新表格；
- 性别列使用自定义 `QComboBox` 代理，可在表格中直接下拉修改；
- 登录、首页、患者管理、编辑患者、科室管理、医生管理、注册对话框
  使用 `.ui` 文件搭建，顶部栏和动态控件由代码创建，QSS 统一界面风格。

## 数据一致性验证记录

已在开发机完成以下验证：

| 场景 | 结果 |
|---|---|
| 新增患者后查询数据库 | 新增行字段与表单一致，表格行数 +1 |
| 重复身份证号新增 | 被唯一约束拦截，提示具体错误，数据库行数不变 |
| 修改姓名/手机号 | 表格立即刷新，重新打开程序后数据仍为修改后的值 |
| 查询不存在的关键字 | 表格中央显示“未找到匹配记录”，清空后恢复全部记录 |
| 删除并确认 | 表格行消失，数据库对应记录同步删除 |
| 取消删除 | 数据保持不变 |
| 数据库连接失败 | 启动时弹出错误对话框并显示数据库路径 |
| 注册新用户 | 写入 `User` 表，密码为 SHA-256，可用新账号登录 |
| 新增科室/修改科室/重名 | 表格刷新，重名被拦截 |
| 删除有医生的科室 | 被业务检查和外键约束拦截 |
| 新增/修改/删除医生 | 科室、性别、年龄显示正确，工号唯一校验，数据库同步 |
| 科室“医生”列 | 新增医生后刷新，科室对应医生姓名更新 |
| 旧数据库升级 | 启动时自动给 Doctor 表补 SEX、AGE 列 |
| 重新初始化数据库 | 患者编号从 1 开始，科室/医生编号从 1 开始 |
| `data/init.sql` 重复执行 | 使用 `IF NOT EXISTS` / `INSERT OR IGNORE`，不会产生重复数据 |

## 修改学号姓名

打开 `appinfo.h`，替换：

```cpp
inline const QString StudentId = QStringLiteral("2023000000");
inline const QString StudentName = QStringLiteral("张三");
```

登录页右下角和首页右下角会同步显示。

## Git 提交阶段

1. `feat(lab3): 设计登录、首页、患者与编辑界面`
2. `feat(lab3): 接入 SQLite 数据库并初始化患者表`
3. `feat(lab3): 实现登录校验与用户注册`
4. `feat(lab3): 实现患者列表、查询与删除`
5. `feat(lab3): 完成患者新增修改与表单校验`
6. `feat(lab3): 补充科室、医生与历史记录表`
7. `feat(lab3): 实现科室与医生管理`
8. `feat(lab3): 完善患者、医生与科室信息展示`

界面使用 Qt Designer 的 `.ui` 文件：

- `view/loginpage.ui`
- `view/welcomepage.ui`
- `view/patientpage.ui`
- `view/patienteditpage.ui`
- `view/departmentpage.ui`
- `view/doctorpage.ui`
- `view/departmentdialog.ui`
- `view/doctordialog.ui`
- `view/registerdialog.ui`
