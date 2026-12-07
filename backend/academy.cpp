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

namespace {

long long now() {
    return chrono::duration_cast<chrono::seconds>(
               chrono::system_clock::now().time_since_epoch())
        .count();
}

bool validId(const string &id) {
    if (id.empty() || id.size() > 32) return false;
    for (unsigned char c : id)
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
              c == '_' || c == '-'))
            return false;
    return true;
}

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

string passwordSalt(const string &password) {
    if (!schoolcrypto::validPassword(password))
        throw invalid_argument("密码需要 8–128 个字符，不能包含控制字符");
    return schoolcrypto::randomHex(16);
}

}  // namespace

Academy::Academy(Dao &database) : dao(database) {
    // 管理员凭据来自服务器配置；重启后旧管理员会话需重新认证。
    dao.deleteAdminSessions();
}

void Academy::checkStorage() { dao.checkHealth(); }

void Academy::registerPerson(Person &person, const string &password) {
    auto salt = passwordSalt(password), hash = schoolcrypto::derive(password, salt);
    dao.registerPerson(person, salt, hash, schoolcrypto::PasswordIterations);
}

void Academy::createAccount(const string &id, const string &password) {
    unique_ptr<Person> person(dao.findById(id));
    if (!person) throw invalid_argument("人员不存在");
    auto salt = passwordSalt(password), hash = schoolcrypto::derive(password, salt);
    dao.createAccount(id, salt, hash, schoolcrypto::PasswordIterations);
}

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

bool Academy::removeAccount(const string &id) { return dao.removeAccount(id); }

bool Academy::cancel(const string &id, const string &password) {
    if (!verify(id, password)) return false;
    return dao.remove(id);
}

void Academy::changePassword(const string &id, const string &oldPassword,
                             const string &newPassword) {
    if (!verify(id, oldPassword)) throw invalid_argument("原密码不正确");
    auto salt = passwordSalt(newPassword), hash = schoolcrypto::derive(newPassword, salt);
    dao.changePassword(id, salt, hash, schoolcrypto::PasswordIterations);
}

string Academy::createSession(const string &id, bool admin) {
    auto token = schoolcrypto::randomHex();
    auto hash = schoolcrypto::digest(token);
    dao.createSession(hash, admin ? string() : id, admin, now() + SessionSeconds);
    return token;
}

Identity Academy::session(const string &token) {
    if (token.size() != 64) return {};
    Dao::SessionRow row;
    if (!dao.findSession(schoolcrypto::digest(token), row)) return {};
    return {true, row.admin, row.personId};
}

void Academy::logout(const string &token) {
    if (token.empty()) return;
    dao.deleteSession(schoolcrypto::digest(token));
}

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

bool Academy::removeCourse(const string &id) { return dao.removeCourse(id); }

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

bool Academy::removeGrade(const string &courseId, const string &studentId) {
    return dao.removeGrade(courseId, studentId);
}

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

bool Academy::teaches(const string &courseId, const string &personId) {
    Dao::CourseRow course;
    if (!dao.findCourse(courseId, course)) return false;
    if (course.teacherId != personId) return false;
    unique_ptr<Person> person(dao.findById(personId));
    return person && dynamic_cast<Teacher *>(person.get()) != nullptr;
}

json Academy::exportFile(const string &filename) {
    lock_guard<mutex> exportGuard(exportMutex);
    json result = dao.snapshot();
    auto temporary = filename + ".tmp";
    {
        ofstream stream(temporary, ios::binary);
        if (!stream) throw runtime_error("无法创建导出文件");
        stream << result.dump(2);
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
    json verified;
    input >> verified;
    if (verified != result) throw runtime_error("导出文件校验失败");
    return verified;
}
