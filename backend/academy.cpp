#include "academy.h"
#include "academic.h"
#include "crypto.h"
#include "student.h"
#include "teacher.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <stdexcept>

using nlohmann::json;
using namespace std;

// 业务层辅助函数：时间、编号校验、JSON 字段读取与密码盐
namespace {

// 返回当前 Unix 秒数，用于会话过期与导出时间
long long now() {
    return chrono::duration_cast<chrono::seconds>(
               chrono::system_clock::now().time_since_epoch())
        .count();
}

// 编号只允许 1–32 位字母、数字、下划线或连字符
bool validId(const string &id) {
    if (id.empty() || id.size() > 32) return false;
    for (unsigned char c : id)
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
              c == '_' || c == '-'))
            return false;
    return true;
}

// 读取字符串字段并去除首尾空白；拒绝空值、超长值和控制字符
string field(const json &value, const char *key, bool optional = false) {
    if (optional && !value.contains(key)) return "";
    if (!value.contains(key) || !value.at(key).is_string())
        throw invalid_argument(string("无效字段：") + key);
    string text = value.at(key).get<string>();
    auto first = text.find_first_not_of(" \t\r\n");
    auto last = text.find_last_not_of(" \t\r\n");
    text = first == string::npos ? "" : text.substr(first, last - first + 1);
    if ((text.empty() && !optional) || text.size() > 512)
        throw invalid_argument(string("字段为空或过长：") + key);
    for (unsigned char c : text)
        if (c < 32 || c == 127) throw invalid_argument("字段包含控制字符");
    return text;
}

// 校验密码强度并生成随机盐
string passwordSalt(const string &password) {
    if (!schoolcrypto::validPassword(password))
        throw invalid_argument("密码需要 8–128 个字符，不能包含控制字符");
    return schoolcrypto::randomHex(16);
}

}  // namespace

// 构造函数：启动时清除旧管理员会话，管理员凭据只来自服务器环境变量
Academy::Academy(Dao &database) : dao(database) {
    // 管理员凭据来自服务器配置；重启后旧管理员会话需重新认证。
    dao.deleteAdminSessions();
}

// 健康检查：解析五个数据文件，任何损坏都会抛出异常
void Academy::checkStorage() { dao.checkHealth(); }

// 开户：生成盐与散列，把人员和账号一起写入数据文件
void Academy::registerPerson(Person &person, const string &password) {
    auto salt = passwordSalt(password), hash = schoolcrypto::derive(password, salt);
    dao.registerPerson(person, salt, hash, schoolcrypto::PasswordIterations);
}

// 为已有档案开通账号；人员必须存在，重复账号由 Dao 抛出冲突
void Academy::createAccount(const string &id, const string &password) {
    unique_ptr<Person> person(dao.findById(id));
    if (!person) throw invalid_argument("人员不存在");
    auto salt = passwordSalt(password), hash = schoolcrypto::derive(password, salt);
    dao.createAccount(id, salt, hash, schoolcrypto::PasswordIterations);
}

// 登录校验：用保存的盐和迭代次数重新计算 PBKDF2 散列并做常量时间比较
bool Academy::verify(const string &id, const string &password) {
    if (!schoolcrypto::validPassword(password)) return false;
    Dao::AccountRow row;
    bool found = false;
    try {
        found = dao.findAccount(id, row);
    } catch (const exception &) {
        throw;
    }
    // 账号不存在时也用等长假数据计算一次，避免通过响应时间枚举账号。
    string salt = found ? row.salt : string(32, '0');
    string hash = found ? row.hash : string(64, '0');
    int iterations = found ? static_cast<int>(row.iterations) : schoolcrypto::PasswordIterations;
    bool matched = schoolcrypto::equal(hash, schoolcrypto::derive(password, salt, iterations));
    return found && matched;
}

// 账号列表：关联人员姓名和类别，供管理员页面展示
json Academy::accounts() {
    json result = json::array();
    for (const auto &row : dao.accounts()) {
        unique_ptr<Person> person(dao.findById(row.personId));
        if (!person) continue;
        result.push_back({{"personId", row.personId},
                          {"name", person->getName()},
                          {"type", person->getType()}});
    }
    return result;
}

// 关闭账号：保留人员档案，同时注销该人员的全部会话
bool Academy::removeAccount(const string &id) { return dao.removeAccount(id); }

// 个人销户：再次验证密码后删除人员及其账号、成绩等关联数据
bool Academy::cancel(const string &id, const string &password) {
    if (!verify(id, password)) return false;
    return dao.remove(id);
}

// 修改密码：验证旧密码后更换盐与散列，并使旧会话全部失效
void Academy::changePassword(const string &id, const string &oldPassword,
                             const string &newPassword) {
    if (!verify(id, oldPassword)) throw invalid_argument("原密码不正确");
    auto salt = passwordSalt(newPassword), hash = schoolcrypto::derive(newPassword, salt);
    dao.changePassword(id, salt, hash, schoolcrypto::PasswordIterations);
}

// 创建会话：随机令牌返回浏览器，数据文件只保存其 SHA-256 散列
string Academy::createSession(const string &id, bool admin) {
    auto token = schoolcrypto::randomHex();
    auto hash = schoolcrypto::digest(token);
    dao.createSession(hash, admin ? string() : id, admin, now() + SessionSeconds);
    return token;
}

// 校验会话令牌：令牌长度、散列和过期时间全部通过才返回身份
Identity Academy::session(const string &token) {
    if (token.size() != 64) return {};
    Dao::SessionRow row;
    if (!dao.findSession(schoolcrypto::digest(token), row)) return {};
    return {true, row.admin, row.personId};
}

// 退出登录：删除对应会话记录
void Academy::logout(const string &token) {
    if (token.empty()) return;
    dao.deleteSession(schoolcrypto::digest(token));
}

// 课程列表：附带授课人员姓名，便于页面直接展示
json Academy::courses() {
    json result = json::array();
    for (const auto &row : dao.courses()) {
        string teacherName;
        if (!row.teacherId.empty()) {
            unique_ptr<Person> teacher(dao.findById(row.teacherId));
            if (teacher) teacherName = teacher->getName();
        }
        result.push_back({{"id", row.id},
                          {"name", row.name},
                          {"credit", row.creditHundredths / 100.0},
                          {"teacherId", row.teacherId},
                          {"teacherName", teacherName}});
    }
    return result;
}

// 新增或修改课程：校验编号、学分和授课人员类型
void Academy::saveCourse(const json &course, bool update) {
    auto id = field(course, "id"), name = field(course, "name"),
         teacherId = field(course, "teacherId", true);
    if (!validId(id) || (!teacherId.empty() && !validId(teacherId)))
        throw invalid_argument("课程编号或教师编号不合法");
    if (!course.contains("credit") || !course.at("credit").is_number())
        throw invalid_argument("学分必须是数字");
    double credit = course.at("credit").get<double>();
    if (!std::isfinite(credit) || credit <= 0 || credit > 30 ||
        std::abs(credit * 100 - std::round(credit * 100)) > 1e-7)
        throw invalid_argument("学分须大于 0、不超过 30，最多两位小数");
    if (!teacherId.empty()) {
        unique_ptr<Person> teacher(dao.findById(teacherId));
        if (!teacher || !dynamic_cast<Teacher *>(teacher.get()))
            throw invalid_argument("授课教师必须是教师或研究生");
    }
    Dao::CourseRow row{id, name, static_cast<long long>(std::round(credit * 100)), teacherId};
    if (!dao.saveCourse(row, update) && update) throw invalid_argument("课程不存在");
}

// 删除课程：同时删除该课程的全部成绩
bool Academy::removeCourse(const string &id) { return dao.removeCourse(id); }

// 录入或修改成绩：只允许本科生/研究生，分数按 0.01 分取整保存
void Academy::saveGrade(const string &courseId, const json &grade) {
    auto id = field(grade, "studentId");
    if (!validId(id) || !validId(courseId) || !grade.contains("score") ||
        !grade.at("score").is_number())
        throw invalid_argument("学号或成绩格式不正确");
    double score = grade.at("score").get<double>();
    if (!std::isfinite(score) || !inRange(score, 0.0, 100.0) ||
        std::abs(score * 100 - std::round(score * 100)) > 1e-7)
        throw invalid_argument("成绩须为 0–100 分，最多两位小数");
    unique_ptr<Person> person(dao.findById(id));
    if (!person || !dynamic_cast<Student *>(person.get()))
        throw invalid_argument("只能为本科生或研究生录入成绩");
    Dao::CourseRow course;
    if (!dao.findCourse(courseId, course)) throw invalid_argument("课程不存在");
    dao.saveGrade(courseId, id, static_cast<long long>(std::round(score * 100)));
}

// 删除一条成绩记录
bool Academy::removeGrade(const string &courseId, const string &studentId) {
    return dao.removeGrade(courseId, studentId);
}

// 单门课程排名：排序后扫描，同分并列（95、95、88 -> 1、1、3）
json Academy::ranking(const string &courseId) {
    vector<Grade> values;
    map<string, string> names;
    for (const auto &row : dao.gradesForCourse(courseId)) {
        unique_ptr<Person> person(dao.findById(row.studentId));
        if (!person) continue;
        values.emplace_back(row.studentId, static_cast<int>(row.hundredths));
        names[row.studentId] = person->getName();
    }
    std::sort(values.begin(), values.end());
    json result = json::array();
    int rank = 0, previous = -1;
    for (size_t i = 0; i < values.size(); ++i) {
        const auto &value = values[i];
        if (value.getHundredths() != previous) {
            rank = static_cast<int>(i) + 1;
            previous = value.getHundredths();
        }
        result.push_back({{"studentId", value.getStudentId()},
                          {"name", names[value.getStudentId()]},
                          {"score", value.getHundredths() / 100.0},
                          {"rank", rank}});
    }
    return result;
}

// 学生本人课程：只返回本人成绩与名次，不泄露其他学生明细
json Academy::studentCourses(const string &studentId) {
    auto all = courses();
    json result = json::array();
    for (const auto &course : all) {
        auto grades = ranking(course.at("id"));
        json item = course;
        item["score"] = nullptr;
        item["rank"] = nullptr;
        item["participants"] = grades.size();
        for (const auto &grade : grades)
            if (grade.at("studentId") == studentId) {
                item["score"] = grade.at("score");
                item["rank"] = grade.at("rank");
                break;
            }
        result.push_back(item);
    }
    return result;
}

// 判断某人是否为该课程授课人员（用于成绩维护权限）
bool Academy::teaches(const string &courseId, const string &personId) {
    Dao::CourseRow course;
    if (!dao.findCourse(courseId, course)) return false;
    if (course.teacherId != personId) return false;
    unique_ptr<Person> person(dao.findById(personId));
    return person && dynamic_cast<Teacher *>(person.get()) != nullptr;
}

// 导出：内存快照写临时文件、设置权限、原子替换并回读校验
string Academy::exportFile(const string &filename) {
    lock_guard<mutex> exportGuard(exportMutex);
    string result = dao.exportText();
    auto temporary = filename + ".tmp";
    {
        ofstream stream(temporary, ios::binary);
        if (!stream) throw runtime_error("无法创建导出文件");
        stream << result;
        stream.close();
        if (!stream) throw runtime_error("导出文件写入失败");
    }
    std::filesystem::permissions(temporary, std::filesystem::perms::owner_read |
                                                std::filesystem::perms::owner_write);
#ifdef _WIN32
    std::filesystem::remove(filename);
#endif
    std::filesystem::rename(temporary, filename);
    // 回读校验避免把失败的写入报告为成功。
    ifstream input(filename, ios::binary);
    string verified((istreambuf_iterator<char>(input)), istreambuf_iterator<char>());
    if (verified != result) throw runtime_error("导出文件校验失败");
    return verified;
}
