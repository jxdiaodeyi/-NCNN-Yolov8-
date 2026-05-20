#ifndef DATABASEMANAGER_H
#define DATABASEMANAGER_H

#include <QString>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <map>
#include <vector>
#include <QDateTime>

class DatabaseManager
{
public:
    DatabaseManager();
    ~DatabaseManager();

    bool initDatabase(const QString& dbPath);

    // ⭐ 签名升级：读取所有用户及名下的独立多姿态向量组
    std::map<QString, std::vector<std::vector<float>>> loadAllFaces();

    // ⭐ 签名升级：支持将多实例二维特征无缝持久化写入数据库
    bool registerUser(const QString& name, const std::vector<std::vector<float>>& features, const QString& imagePath);

    bool recordAttendance(const QString& name);

    // 后盘统计与人员管理维持原状
    int getTotalUserCount();
    int getTodayCheckinCount();
    std::map<QString, int> getLast7DaysCheckinCounts();
    void injectMockData();

    QStringList getAllUserNames(const QString& searchFilter = "");
    bool isUserCheckedToday(const QString& name);
    double getUser7DayRate(const QString& name);
    bool updateUserName(const QString& oldName, const QString& newName);
    bool deleteUser(const QString& name);

private:
    QSqlDatabase db;
};

#endif // DATABASEMANAGER_H
