/* 文本文件数据访问层：people/accounts/sessions/courses/grades 五个 .txt 文件。
 * 每行一条记录，字段用 | 分隔；字段内的反斜杠、竖线、换行使用转义保存。
 * 所有写操作在同一把互斥锁内完成，先写临时文件再原子替换，避免读到半个文件。
 */
#ifndef DAO_H
#define DAO_H

#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>
#include "json.hpp"
#include "person.h"

using namespace std;

// 仅代表工号主键/唯一约束冲突；其他存储故障抛 runtime_error。
// 仅用于“编号/账号已存在”这类可预期冲突，其他存储错误抛 runtime_error
class DaoDuplicateError : public runtime_error {
public:
    explicit DaoDuplicateError(const string& message) : runtime_error(message) {}
};

class Dao {
public:
    struct AccountRow {
        string personId, salt, hash;
        long long iterations = 0;
    };
    struct SessionRow {
        string tokenHash, personId;
        bool admin = false;
        long long expires = 0;
    };
    struct CourseRow {
        string id, name;
        long long creditHundredths = 0;
        string teacherId;
    };
    struct GradeRow {
        string courseId, studentId;
        long long hundredths = 0;
    };

    Dao();
    ~Dao();

    // 成功返回 true；目录不可用或文件损坏抛 runtime_error，调用方须停止启动。
    bool open(const string& directory);
    void close();
    const string& dataDirectory() const { return dir; }

    // 人员
    vector<Person*> all();
    Person* findById(const string& id);
    bool exists(const string& id);
    bool insert(Person* person);                         // 重复工号抛 DaoDuplicateError
    bool update(const string& originalId, Person* person);  // 返回 false 仅表示原记录不存在
    bool remove(const string& id);

    // 账号
    vector<AccountRow> accounts();
    bool findAccount(const string& id, AccountRow& out);
    bool accountExists(const string& id);
    bool createAccount(const string& id, const string& salt, const string& hash,
                       long long iterations);  // 重复账号抛 DaoDuplicateError
    bool removeAccount(const string& id);

    // 会话
    void purgeExpiredSessions(long long now);
    void createSession(const string& tokenHash, const string& personId, bool admin,
                       long long expires);
    bool findSession(const string& tokenHash, SessionRow& out);
    void deleteSession(const string& tokenHash);
    void deleteSessionsForPerson(const string& personId);
    void deleteAdminSessions();

    // 课程
    vector<CourseRow> courses();
    bool findCourse(const string& id, CourseRow& out);
    bool saveCourse(const CourseRow& course, bool update);
    bool removeCourse(const string& id);  // 同时删除该课程的全部成绩

    // 成绩
    vector<GradeRow> gradesForCourse(const string& courseId);
    void saveGrade(const string& courseId, const string& studentId, long long hundredths);
    bool removeGrade(const string& courseId, const string& studentId);

    // 组合操作（开户、改密、导出、健康检查）
    void registerPerson(Person& person, const string& salt, const string& hash,
                        long long iterations);
    void changePassword(const string& id, const string& salt, const string& hash,
                        long long iterations);
    nlohmann::json snapshot();
    std::string exportText();
    void checkHealth();

private:
    string dir;
    mutable std::mutex dbMutex;

    string path(const string& name) const;
    vector<string> readLines(const string& name) const;
    void writeLines(const string& name, const vector<string>& lines) const;
    void ensureFiles();
    void validateFiles() const;

    static string escapeField(const string& text);
    static string unescapeField(const string& text);
    static vector<string> splitLine(const string& line);
    static bool validUtf8(const string& text);
    static string formatDouble(double value);
    static string personToLine(const Person& person);
    static Person* personFromLine(const string& line);
    static vector<string> personFields(const Person& person);
};

#endif  // DAO_H
