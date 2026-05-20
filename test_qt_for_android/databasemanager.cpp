#include "databasemanager.h"
#include <QDebug>

DatabaseManager::DatabaseManager() {}

DatabaseManager::~DatabaseManager() {
    if (db.isOpen()) db.close();
}

bool DatabaseManager::initDatabase(const QString& dbPath) {
    db = QSqlDatabase::addDatabase("QSQLITE");
    db.setDatabaseName(dbPath);

    if (!db.open()) {
        qDebug() << "数据库打开失败:" << db.lastError().text();
        return false;
    }

    QSqlQuery query;

    //query.exec("DROP TABLE IF EXISTS users");
   // query.exec("DROP TABLE IF EXISTS attendance_logs");


    // users 表，加入 image_path 和 reg_time
    query.exec("CREATE TABLE IF NOT EXISTS users ("
               "id INTEGER PRIMARY KEY AUTOINCREMENT, "
               "name TEXT UNIQUE, "
               "feature BLOB, "
               "image_path TEXT, "
               "reg_time DATETIME DEFAULT CURRENT_TIMESTAMP)");

    //新建 attendance_logs 打卡流水表
    query.exec("CREATE TABLE IF NOT EXISTS attendance_logs ("
               "id INTEGER PRIMARY KEY AUTOINCREMENT, "
               "name TEXT, "
               "check_time DATETIME DEFAULT CURRENT_TIMESTAMP)");

    return true;
}

std::map<QString, std::vector<std::vector<float>>> DatabaseManager::loadAllFaces() {
    std::map<QString, std::vector<std::vector<float>>> face_map;
    QSqlQuery query("SELECT name, feature FROM users");

    while (query.next()) {
        QString name = query.value(0).toString();
        QByteArray blobData = query.value(1).toByteArray();

        // 高阶反序列化：自动按 128 维步长切割长 BLOB 数据
        int total_bytes = blobData.size();
        int num_floats = total_bytes / sizeof(float);

        if (num_floats > 0 && num_floats % 128 == 0) {
            const float* ptr = reinterpret_cast<const float*>(blobData.constData());
            int instances = num_floats / 128;
            std::vector<std::vector<float>> embs;

            for (int i = 0; i < instances; ++i) {
                std::vector<float> single_emb(ptr + i * 128, ptr + (i + 1) * 128);
                embs.push_back(single_emb);
            }
            face_map[name] = embs;
        }
    }
    return face_map;
}

bool DatabaseManager::registerUser(const QString& name, const std::vector<std::vector<float>>& features, const QString& imagePath) {
    // 高阶序列化：将二维多实例容器平摊合并为一维连续浮点内存块
    std::vector<float> flat_features;
    for (const auto& emb : features) {
        flat_features.insert(flat_features.end(), emb.begin(), emb.end());
    }

    QByteArray blobData(reinterpret_cast<const char*>(flat_features.data()), flat_features.size() * sizeof(float));

    QSqlQuery query;
    query.prepare("INSERT INTO users (name, feature, image_path) VALUES (:name, :feature, :img)");
    query.bindValue(":name", name);
    query.bindValue(":feature", blobData);
    query.bindValue(":img", imagePath);
    return query.exec();
}


bool DatabaseManager::recordAttendance(const QString& name) {
    QSqlQuery query;
    query.prepare("INSERT INTO attendance_logs (name) VALUES (:name)");
    query.bindValue(":name", name);
    return query.exec();
}
// ==========================================
// 1. 获取总注册人数
// ==========================================
int DatabaseManager::getTotalUserCount() {
    QSqlQuery query("SELECT COUNT(*) FROM users");
    if (query.next()) {
        return query.value(0).toInt();
    }
    return 0;
}

// ==========================================
// 2. 获取今日打卡人数 (自动去重)
// ==========================================
int DatabaseManager::getTodayCheckinCount() {
    QSqlQuery query;
    // 使用 date('now', 'localtime') 获取手机当前的本地日期
    query.exec("SELECT COUNT(DISTINCT name) FROM attendance_logs "
               "WHERE date(check_time, 'localtime') = date('now', 'localtime')");
    if (query.next()) {
        return query.value(0).toInt();
    }
    return 0;
}

// ==========================================
// 3. 获取近 7 日每日打卡人数 (核心难点)
// ==========================================
std::map<QString, int> DatabaseManager::getLast7DaysCheckinCounts() {
    std::map<QString, int> daily_counts;

    // 技巧 1：先用 C++ 把最近 7 天的日期生成出来，初始打卡人数设为 0。
    // 为什么要这样做？因为如果某天完全没人打卡，数据库里就没这天的数据，折线图就会断掉！
    for (int i = 6; i >= 0; --i) {
        QString dateStr = QDateTime::currentDateTime().addDays(-i).toString("yyyy-MM-dd");
        daily_counts[dateStr] = 0;
    }

    // 技巧 2：去数据库查询最近 7 天有打卡记录的日子
    QSqlQuery query;
    query.exec("SELECT date(check_time, 'localtime'), COUNT(DISTINCT name) "
               "FROM attendance_logs "
               "WHERE date(check_time, 'localtime') >= date('now', '-6 days', 'localtime') "
               "GROUP BY date(check_time, 'localtime')");

    // 技巧 3：把数据库查到的真实打卡人数，覆盖掉之前初始化的 0
    while (query.next()) {
        QString dateStr = query.value(0).toString();
        int count = query.value(1).toInt();

        // 安全检查，确保日期格式对得上
        if (daily_counts.find(dateStr) != daily_counts.end()) {
            daily_counts[dateStr] = count;
        }
    }

    return daily_counts;
}

void DatabaseManager::injectMockData() {
    QSqlQuery query;

    // 1. 先清空之前的脏数据，确保测试环境干净
    query.exec("DELETE FROM users");
    query.exec("DELETE FROM attendance_logs");
    // 重置自增 ID
    query.exec("DELETE FROM sqlite_sequence WHERE name='users'");
    query.exec("DELETE FROM sqlite_sequence WHERE name='attendance_logs'");

    // 2. 伪造 10 个用户的名字
    QStringList mockNames = {"张三", "李四", "王建国", "赵六", "孙悟空",
                             "唐三藏", "猪八戒", "沙悟净", "周杰伦", "林俊杰"};

    // 随便弄一个假的 128 维特征占位符
    std::vector<float> fakeFeature(128, 0.1f);
    QByteArray blobData(reinterpret_cast<const char*>(fakeFeature.data()), fakeFeature.size() * sizeof(float));

    // 3. 批量插入用户表
    db.transaction(); // 开启事务，加速批量插入
    for (const QString& name : mockNames) {
        query.prepare("INSERT INTO users (name, feature, image_path) VALUES (:name, :feature, :img)");
        query.bindValue(":name", name);
        query.bindValue(":feature", blobData);
        query.bindValue(":img", "/mock/path/avatar.jpg"); // 随便写个假路径
        query.exec();
    }

    // 4. 批量伪造打卡记录 (近 7 天)
    // 假设：第 0 天(今天)打卡了 8 人，第 1 天前打卡 9 人，第 2 天前打卡 5 人...
    int mockAttendanceCounts[7] = {8, 9, 5, 10, 7, 8, 6};

    for (int daysAgo = 0; daysAgo < 7; ++daysAgo) {
        int countToday = mockAttendanceCounts[daysAgo];

        // 每天挑出 countToday 个人算作打卡成功
        for (int i = 0; i < countToday; ++i) {
            query.prepare(QString("INSERT INTO attendance_logs (name, check_time) "
                                  "VALUES (:name, datetime('now', '-%1 days', 'localtime'))").arg(daysAgo));
            query.bindValue(":name", mockNames[i]);
            query.exec();
        }
    }
    db.commit(); // 提交事务

    qDebug() << "=======================================";
    qDebug() << "🧪 测试数据注入完毕！成功伪造 10 名用户及近 7 日打卡流水。";
    qDebug() << "=======================================";
}

// 今日是否打卡
bool DatabaseManager::isUserCheckedToday(const QString& name) {
    QSqlQuery query;
    query.prepare("SELECT COUNT(*) FROM attendance_logs WHERE name = :name "
                  "AND date(check_time, 'localtime') = date('now', 'localtime')");
    query.bindValue(":name", name);
    return query.exec() && query.next() && query.value(0).toInt() > 0;
}

// 计算近7天打卡百分比 (打了几天 / 7天)
double DatabaseManager::getUser7DayRate(const QString& name) {
    QSqlQuery query;
    query.prepare("SELECT COUNT(DISTINCT date(check_time, 'localtime')) FROM attendance_logs "
                  "WHERE name = :name AND date(check_time, 'localtime') >= date('now', '-6 days', 'localtime')");
    query.bindValue(":name", name);
    if (query.exec() && query.next()) {
        return (query.value(0).toDouble() / 7.0) * 100.0;
    }
    return 0.0;
}

// 删除用户（注意：要同时删除照片文件！）
bool DatabaseManager::deleteUser(const QString& name) {
    QSqlQuery query;
    // 1. 删打卡记录
    query.prepare("DELETE FROM attendance_logs WHERE name = :name");
    query.bindValue(":name", name);
    query.exec();
    // 2. 删用户表
    query.prepare("DELETE FROM users WHERE name = :name");
    query.bindValue(":name", name);
    return query.exec();
}


// ==========================================
// 修改用户姓名 (核心：使用事务保证两张表同步修改)
// ==========================================
bool DatabaseManager::updateUserName(const QString& oldName, const QString& newName) {
    // 1. 查重防撞：检查新名字是否已经被别人占用了
    QSqlQuery checkQuery;
    checkQuery.prepare("SELECT COUNT(*) FROM users WHERE name = :newName");
    checkQuery.bindValue(":newName", newName);
    if (checkQuery.exec() && checkQuery.next()) {
        if (checkQuery.value(0).toInt() > 0) {
            qDebug() << "修改失败：新名字已存在！";
            return false;
        }
    }

    // 2. 开启数据库事务 (极其重要！保证下面两步同生共死)
    db.transaction();

    QSqlQuery query;
    bool success = true;

    // 3. 修改 users 表中的名字
    query.prepare("UPDATE users SET name = :newName WHERE name = :oldName");
    query.bindValue(":newName", newName);
    query.bindValue(":oldName", oldName);
    if (!query.exec()) {
        qDebug() << "修改 users 表失败:" << query.lastError().text();
        success = false;
    }

    // 4. 同步修改 attendance_logs 考勤流水表中的名字
    if (success) {
        query.prepare("UPDATE attendance_logs SET name = :newName WHERE name = :oldName");
        query.bindValue(":newName", newName);
        query.bindValue(":oldName", oldName);
        if (!query.exec()) {
            qDebug() << "修改 attendance_logs 表失败:" << query.lastError().text();
            success = false;
        }
    }

    // 5. 提交或回滚
    if (success) {
        db.commit(); // 全部成功，正式写入硬盘
        return true;
    } else {
        db.rollback(); // 只要有一步失败，全部撤销，保护数据安全
        return false;
    }
}
