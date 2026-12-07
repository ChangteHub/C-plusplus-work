#include "dao.h"
#include "adminstaff.h"
#include "graduate.h"
#include "student.h"
#include "teacher.h"
#include "worker.h"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <sstream>

using namespace std;
namespace fs = std::filesystem;

// 文本文件采用“每行一条记录、| 分隔字段”的格式；
// 字段中的反斜杠、竖线、换行按转义规则保存，避免破坏行结构。
namespace {

const char* kPeople = "people.txt";
const char* kAccounts = "accounts.txt";
const char* kSessions = "sessions.txt";
const char* kCourses = "courses.txt";
const char* kGrades = "grades.txt";

// 解析整数字段；格式错误时抛出带字段名的存储异常
long long parseInteger(const string& text, const char* field) {
    size_t used = 0;
    try {
        long long value = stoll(text, &used);
        if (used != text.size()) throw invalid_argument("");
        return value;
    } catch (...) {
        throw runtime_error(string("存储文件的整数字段无效: ") + field);
    }
}

// 解析浮点字段；格式错误时抛出带字段名的存储异常
double parseNumber(const string& text, const char* field) {
    size_t used = 0;
    try {
        double value = stod(text, &used);
        if (used != text.size()) throw invalid_argument("");
        return value;
    } catch (...) {
        throw runtime_error(string("存储文件的数字字段无效: ") + field);
    }
}

// 读取指定下标字段；兼容旧版 10 字段记录，缺失字段使用默认值
string fieldAt(const vector<string>& fields, size_t index, const string& fallback = "") {
    return index < fields.size() ? fields[index] : fallback;
}

// 把 Unix 秒数格式化为“年-月-日 时:分:秒”，便于阅读导出文件。
string formatTimestamp(long long seconds) {
    time_t value = static_cast<time_t>(seconds);
    tm parts{};
#ifdef _WIN32
    localtime_s(&parts, &value);
#else
    localtime_r(&value, &parts);
#endif
    char buffer[32];
    strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &parts);
    return buffer;
}

}  // namespace

Dao::Dao() = default;
Dao::~Dao() { close(); }

// 拼接数据目录下的文件路径
string Dao::path(const string& name) const {
    return (fs::path(dir) / name).string();
}

// 首启动时创建五个空数据文件，后续直接复用
void Dao::ensureFiles() {
    for (const char* name : {kPeople, kAccounts, kSessions, kCourses, kGrades}) {
        string file = path(name);
        if (!fs::exists(file)) {
            ofstream create(file, ios::binary);
            if (!create) throw runtime_error("无法创建存储文件: " + file);
        }
    }
}

// 打开数据目录：创建目录与文件、校验全部记录，并把旧版 10 字段补齐为 16 字段
bool Dao::open(const string& directory) {
    lock_guard<mutex> guard(dbMutex);
    error_code error;
    if (fs::exists(directory)) {
        if (!fs::is_directory(directory)) throw runtime_error("数据目录不可用: " + directory);
    } else {
        fs::create_directories(directory, error);
        if (error) throw runtime_error("无法创建数据目录: " + directory + " (" + error.message() + ")");
    }
    dir = directory;
    ensureFiles();
    validateFiles();
    // 旧版本只有 10 个字段，启动时统一补齐为 16 个字段并回写。
    auto legacy = readLines(kPeople);
    bool migration = false;
    vector<string> normalized;
    for (const auto& line : legacy) {
        if (splitLine(line).size() != 16) migration = true;
        unique_ptr<Person> person(personFromLine(line));
        normalized.push_back(personToLine(*person));
    }
    if (migration) writeLines(kPeople, normalized);
    return true;
}

// 释放数据目录状态；文本文件无需关闭句柄
void Dao::close() {
    lock_guard<mutex> guard(dbMutex);
    dir.clear();
}

// 严格校验 UTF-8：拒绝超过范围、代理区与无效续字节，防止损坏内容进入内存
bool Dao::validUtf8(const string& text) {
    size_t i = 0;
    while (i < text.size()) {
        unsigned char lead = static_cast<unsigned char>(text[i++]);
        size_t extra = 0;
        unsigned int cp = 0, minimum = 0;
        if (lead < 0x80) continue;
        if (lead >= 0xC2 && lead <= 0xDF) { cp = lead & 0x1F; extra = 1; minimum = 0x80; }
        else if (lead >= 0xE0 && lead <= 0xEF) { cp = lead & 0x0F; extra = 2; minimum = 0x800; }
        else if (lead >= 0xF0 && lead <= 0xF4) { cp = lead & 0x07; extra = 3; minimum = 0x10000; }
        else return false;
        if (extra > text.size() - i) return false;
        while (extra--) {
            unsigned char next = static_cast<unsigned char>(text[i++]);
            if ((next & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (next & 0x3F);
        }
        if (cp < minimum || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
    }
    return true;
}

// 转义字段：反斜杠、竖线、换行、回车，保证一条记录只占一行
string Dao::escapeField(const string& text) {
    string result;
    result.reserve(text.size() + 8);
    for (char c : text) {
        switch (c) {
            case '\\': result += "\\\\"; break;
            case '|': result += "\\|"; break;
            case '\n': result += "\\n"; break;
            case '\r': result += "\\r"; break;
            default: result += c;
        }
    }
    return result;
}

// 反转义字段；遇到未知转义序列视为文件损坏
string Dao::unescapeField(const string& text) {
    string result;
    result.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '\\') {
            result += text[i];
            continue;
        }
        if (++i >= text.size()) throw runtime_error("存储文件包含无效转义");
        switch (text[i]) {
            case '\\': result += '\\'; break;
            case '|': result += '|'; break;
            case 'n': result += '\n'; break;
            case 'r': result += '\r'; break;
            default: throw runtime_error("存储文件包含无效转义");
        }
    }
    return result;
}

// 按未转义的竖线拆分字段，再逐个反转义
vector<string> Dao::splitLine(const string& line) {
    vector<string> fields;
    string current;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (c == '\\' && i + 1 < line.size()) {
            current += c;
            current += line[++i];
        } else if (c == '|') {
            fields.push_back(unescapeField(current));
            current.clear();
        } else {
            current += c;
        }
    }
    fields.push_back(unescapeField(current));
    return fields;
}

string Dao::formatDouble(double value) {
    if (!std::isfinite(value)) throw runtime_error("存储文件包含非有限数值");
    char buffer[64];
    auto result = to_chars(buffer, buffer + sizeof(buffer), value);
    if (result.ec != errc()) throw runtime_error("无法格式化浮点数");
    return string(buffer, result.ptr);
}

vector<string> Dao::personFields(const Person& person) {
    const auto* graduate = dynamic_cast<const GraduateStudent*>(&person);
    const auto* teacher = dynamic_cast<const Teacher*>(&person);
    const auto* admin = dynamic_cast<const AdminStaff*>(&person);
    const auto* student = dynamic_cast<const Student*>(&person);
    const auto* worker = dynamic_cast<const Worker*>(&person);
    if (!graduate && !teacher && !admin && !student && !worker)
        throw runtime_error("不支持的人员类别");

    auto department = [&]() -> string {
        if (graduate) return graduate->getDepartment();
        if (teacher) return teacher->getDepartment();
        if (admin) return admin->getDepartment();
        if (student) return student->getDepartment();
        return worker->getDepartment();
    }();
    string type = graduate ? "Graduate" : teacher ? "Teacher" : admin ? "Admin"
                 : student ? "Student" : "Worker";
    string title = teacher && !graduate ? teacher->getTitle() : "";
    string position = admin ? admin->getPosition() : "";
    string major = student ? student->getMajor() : "";
    string className = student ? student->getClassName() : "";
    string admission = student ? to_string(student->getAdmissionYear()) : "0";
    string job = worker ? worker->getJob() : "";
    string research = graduate ? graduate->getResearchDirection() : "";
    string supervisor = graduate ? graduate->getSupervisor() : "";

    return {type, person.getId(), person.getName(), person.getGender(),
            to_string(person.getAge()), person.getPhone(), department, title, position,
            formatDouble(person.getSalary()), major, className, admission, job, research,
            supervisor};
}

string Dao::personToLine(const Person& person) {
    vector<string> fields = personFields(person);
    string line;
    for (size_t i = 0; i < fields.size(); ++i) {
        if (i) line += '|';
        line += escapeField(fields[i]);
    }
    return line;
}

Person* Dao::personFromLine(const string& line) {
    if (!validUtf8(line)) throw runtime_error("存储文件包含无效 UTF-8");
    vector<string> f = splitLine(line);
    if (f.empty() || f[0].empty()) throw runtime_error("人员记录为空");
    const string& type = f[0];
    auto text = [&](size_t index) { return fieldAt(f, index); };
    int age = static_cast<int>(parseInteger(text(4), "age"));
    double salary = text(9).empty() ? 0.0 : parseNumber(text(9), "salary");
    int year = text(12).empty() ? 0 : static_cast<int>(parseInteger(text(12), "admission_year"));

    if (type == "Teacher")
        return new Teacher(text(1), text(2), text(3), age, text(5), text(6), text(7), salary);
    if (type == "Admin")
        return new AdminStaff(text(1), text(2), text(3), age, text(5), text(6), text(8), salary);
    if (type == "Student")
        return new Undergraduate(text(1), text(2), text(3), age, text(5), text(6), text(10),
                                 text(11), year);
    if (type == "Graduate")
        return new GraduateStudent(text(1), text(2), text(3), age, text(5), text(6), text(10),
                                   text(11), year, text(14), text(15));
    if (type == "Worker")
        return new Worker(text(1), text(2), text(3), age, text(5), text(6), text(13), salary);
    throw runtime_error("存储文件包含未知人员类别: " + type);
}

vector<string> Dao::readLines(const string& name) const {
    string file = (fs::path(dir) / name).string();
    if (!fs::exists(file)) throw runtime_error("存储文件不存在: " + name);
    if (!fs::is_regular_file(file)) throw runtime_error("存储路径不是文件: " + name);
    ifstream input(file, ios::binary);
    if (!input) throw runtime_error("无法读取存储文件: " + name);
    string data((istreambuf_iterator<char>(input)), istreambuf_iterator<char>());
    if (!validUtf8(data)) throw runtime_error("存储文件包含无效 UTF-8: " + name);
    vector<string> lines;
    string current;
    for (char c : data) {
        if (c == '\r') continue;
        if (c == '\n') {
            if (!current.empty()) lines.push_back(current);
            current.clear();
        } else {
            current += c;
        }
    }
    if (!current.empty()) lines.push_back(current);
    return lines;
}

void Dao::writeLines(const string& name, const vector<string>& lines) const {
    string file = (fs::path(dir) / name).string();
    string temporary = file + ".tmp";
    {
        ofstream output(temporary, ios::binary | ios::trunc);
        if (!output) throw runtime_error("无法写入存储文件: " + name);
        for (const auto& line : lines) output << line << '\n';
        output.close();
        if (!output) throw runtime_error("存储文件写入失败: " + name);
    }
    error_code error;
#ifdef _WIN32
    fs::remove(file, error);
    error.clear();
#endif
    fs::rename(temporary, file, error);
    if (error) {
        fs::remove(file, error);
        error.clear();
        fs::rename(temporary, file, error);
        if (error) throw runtime_error("替换存储文件失败: " + name + " (" + error.message() + ")");
    }
}

void Dao::validateFiles() const {
    auto people = readLines(kPeople);
    set<string> ids;
    for (const auto& line : people) {
        unique_ptr<Person> person(personFromLine(line));
        if (!ids.insert(person->getId()).second)
            throw runtime_error("人员文件中存在重复编号: " + person->getId());
    }
    auto accounts = readLines(kAccounts);
    set<string> accountIds;
    for (const auto& line : accounts) {
        auto f = splitLine(line);
        if (f.size() < 4) throw runtime_error("账号文件字段不足");
        if (f[0].empty() || f[1].empty() || f[2].empty())
            throw runtime_error("账号文件字段为空");
        parseInteger(f[3], "iterations");
        if (!accountIds.insert(f[0]).second)
            throw runtime_error("账号文件中存在重复编号: " + f[0]);
    }
    for (const auto& line : readLines(kSessions)) {
        auto f = splitLine(line);
        if (f.size() < 4) throw runtime_error("会话文件字段不足");
        parseInteger(f[2], "is_admin");
        parseInteger(f[3], "expires");
    }
    set<string> courseIds;
    for (const auto& line : readLines(kCourses)) {
        auto f = splitLine(line);
        if (f.size() < 4) throw runtime_error("课程文件字段不足");
        if (f[0].empty() || f[1].empty()) throw runtime_error("课程文件字段为空");
        parseInteger(f[2], "credit_hundredths");
        if (!courseIds.insert(f[0]).second)
            throw runtime_error("课程文件中存在重复编号: " + f[0]);
    }
    set<string> gradeKeys;
    for (const auto& line : readLines(kGrades)) {
        auto f = splitLine(line);
        if (f.size() < 3) throw runtime_error("成绩文件字段不足");
        parseInteger(f[2], "score_hundredths");
        string key = f[0] + "|" + f[1];
        if (!gradeKeys.insert(key).second) throw runtime_error("成绩文件中存在重复记录");
    }
}

void Dao::checkHealth() {
    lock_guard<mutex> guard(dbMutex);
    validateFiles();
}

vector<Person*> Dao::all() {
    lock_guard<mutex> guard(dbMutex);
    vector<Person*> result;
    try {
        for (const auto& line : readLines(kPeople)) result.push_back(personFromLine(line));
    } catch (...) {
        for (Person* person : result) delete person;
        throw;
    }
    return result;
}

Person* Dao::findById(const string& id) {
    lock_guard<mutex> guard(dbMutex);
    for (const auto& line : readLines(kPeople)) {
        unique_ptr<Person> person(personFromLine(line));
        if (person->getId() == id) return person.release();
    }
    return nullptr;
}

bool Dao::exists(const string& id) {
    unique_ptr<Person> person(findById(id));
    return person != nullptr;
}

bool Dao::insert(Person* person) {
    if (!person) throw invalid_argument("不能保存空对象");
    lock_guard<mutex> guard(dbMutex);
    auto lines = readLines(kPeople);
    for (const auto& line : lines) {
        unique_ptr<Person> existing(personFromLine(line));
        if (existing->getId() == person->getId())
            throw DaoDuplicateError("Personnel ID already exists");
    }
    lines.push_back(personToLine(*person));
    writeLines(kPeople, lines);
    return true;
}

bool Dao::update(const string& originalId, Person* person) {
    if (!person) throw invalid_argument("不能保存空对象");
    lock_guard<mutex> guard(dbMutex);
    auto peopleLines = readLines(kPeople);
    size_t index = peopleLines.size();
    for (size_t i = 0; i < peopleLines.size(); ++i) {
        unique_ptr<Person> existing(personFromLine(peopleLines[i]));
        if (existing->getId() == originalId) {
            index = i;
        } else if (existing->getId() == person->getId()) {
            throw DaoDuplicateError("Personnel ID already exists");
        }
    }
    if (index == peopleLines.size()) return false;

    const string newId = person->getId();
    const bool idChanged = newId != originalId;
    peopleLines[index] = personToLine(*person);

    auto accounts = readLines(kAccounts);
    vector<string> accountLines;
    for (const auto& line : accounts) {
        auto f = splitLine(line);
        if (idChanged && f.size() >= 1 && f[0] == originalId) f[0] = newId;
        string rebuilt;
        for (size_t i = 0; i < f.size(); ++i) {
            if (i) rebuilt += '|';
            rebuilt += escapeField(f[i]);
        }
        accountLines.push_back(rebuilt);
    }

    auto sessions = readLines(kSessions);
    vector<string> sessionLines;
    for (const auto& line : sessions) {
        auto f = splitLine(line);
        if (idChanged && f.size() >= 2 && !f[1].empty() && f[1] == originalId) f[1] = newId;
        string rebuilt;
        for (size_t i = 0; i < f.size(); ++i) {
            if (i) rebuilt += '|';
            rebuilt += escapeField(f[i]);
        }
        sessionLines.push_back(rebuilt);
    }

    const bool student = dynamic_cast<Student*>(person) != nullptr;
    const bool teacher = dynamic_cast<Teacher*>(person) != nullptr;

    auto courses = readLines(kCourses);
    vector<string> courseLines;
    for (const auto& line : courses) {
        auto f = splitLine(line);
        if (idChanged && f.size() >= 4 && !f[3].empty() && f[3] == originalId) f[3] = newId;
        if (!teacher && f.size() >= 4 && !f[3].empty() && f[3] == newId) f[3].clear();
        string rebuilt;
        for (size_t i = 0; i < f.size(); ++i) {
            if (i) rebuilt += '|';
            rebuilt += escapeField(f[i]);
        }
        courseLines.push_back(rebuilt);
    }

    auto grades = readLines(kGrades);
    vector<string> gradeLines;
    for (const auto& line : grades) {
        auto f = splitLine(line);
        if (idChanged && f.size() >= 2 && f[1] == originalId) f[1] = newId;
        if (!student && f.size() >= 2 && f[1] == newId) continue;
        string rebuilt;
        for (size_t i = 0; i < f.size(); ++i) {
            if (i) rebuilt += '|';
            rebuilt += escapeField(f[i]);
        }
        gradeLines.push_back(rebuilt);
    }

    writeLines(kPeople, peopleLines);
    writeLines(kAccounts, accountLines);
    writeLines(kSessions, sessionLines);
    writeLines(kCourses, courseLines);
    writeLines(kGrades, gradeLines);
    return true;
}

bool Dao::remove(const string& id) {
    lock_guard<mutex> guard(dbMutex);
    auto peopleLines = readLines(kPeople);
    size_t index = peopleLines.size();
    for (size_t i = 0; i < peopleLines.size(); ++i) {
        unique_ptr<Person> person(personFromLine(peopleLines[i]));
        if (person->getId() == id) { index = i; break; }
    }
    if (index == peopleLines.size()) return false;
    peopleLines.erase(peopleLines.begin() + static_cast<long>(index));

    auto accounts = readLines(kAccounts);
    vector<string> accountLines;
    for (const auto& line : accounts) {
        auto f = splitLine(line);
        if (!f.empty() && f[0] == id) continue;
        accountLines.push_back(line);
    }
    auto sessions = readLines(kSessions);
    vector<string> sessionLines;
    for (const auto& line : sessions) {
        auto f = splitLine(line);
        if (f.size() >= 2 && f[1] == id) continue;
        sessionLines.push_back(line);
    }
    auto courses = readLines(kCourses);
    vector<string> courseLines;
    for (const auto& line : courses) {
        auto f = splitLine(line);
        if (f.size() >= 4 && f[3] == id) f[3].clear();
        string rebuilt;
        for (size_t i = 0; i < f.size(); ++i) {
            if (i) rebuilt += '|';
            rebuilt += escapeField(f[i]);
        }
        courseLines.push_back(rebuilt);
    }
    auto grades = readLines(kGrades);
    vector<string> gradeLines;
    for (const auto& line : grades) {
        auto f = splitLine(line);
        if (f.size() >= 2 && f[1] == id) continue;
        gradeLines.push_back(line);
    }

    writeLines(kPeople, peopleLines);
    writeLines(kAccounts, accountLines);
    writeLines(kSessions, sessionLines);
    writeLines(kCourses, courseLines);
    writeLines(kGrades, gradeLines);
    return true;
}

vector<Dao::AccountRow> Dao::accounts() {
    lock_guard<mutex> guard(dbMutex);
    vector<AccountRow> result;
    for (const auto& line : readLines(kAccounts)) {
        auto f = splitLine(line);
        if (f.size() < 4) throw runtime_error("账号文件字段不足");
        result.push_back({f[0], f[1], f[2], parseInteger(f[3], "iterations")});
    }
    return result;
}

bool Dao::findAccount(const string& id, AccountRow& out) {
    lock_guard<mutex> guard(dbMutex);
    for (const auto& line : readLines(kAccounts)) {
        auto f = splitLine(line);
        if (f.size() < 4) throw runtime_error("账号文件字段不足");
        if (f[0] == id) {
            out = {f[0], f[1], f[2], parseInteger(f[3], "iterations")};
            return true;
        }
    }
    return false;
}

bool Dao::accountExists(const string& id) {
    AccountRow row;
    return findAccount(id, row);
}

bool Dao::createAccount(const string& id, const string& salt, const string& hash,
                        long long iterations) {
    lock_guard<mutex> guard(dbMutex);
    auto lines = readLines(kAccounts);
    for (const auto& line : lines) {
        auto f = splitLine(line);
        if (!f.empty() && f[0] == id) throw DaoDuplicateError("Account exists");
    }
    lines.push_back(escapeField(id) + "|" + escapeField(salt) + "|" + escapeField(hash) + "|" +
                    to_string(iterations));
    writeLines(kAccounts, lines);
    return true;
}

bool Dao::removeAccount(const string& id) {
    lock_guard<mutex> guard(dbMutex);
    auto lines = readLines(kAccounts);
    vector<string> kept;
    bool changed = false;
    for (const auto& line : lines) {
        auto f = splitLine(line);
        if (!f.empty() && f[0] == id) { changed = true; continue; }
        kept.push_back(line);
    }
    if (changed) writeLines(kAccounts, kept);
    // 关闭账号时同时注销该人员的全部会话（对应外键级联）。
    auto sessions = readLines(kSessions);
    vector<string> sessionLines;
    for (const auto& line : sessions) {
        auto f = splitLine(line);
        if (f.size() >= 2 && f[1] == id) continue;
        sessionLines.push_back(line);
    }
    writeLines(kSessions, sessionLines);
    return changed;
}

void Dao::purgeExpiredSessions(long long now) {
    lock_guard<mutex> guard(dbMutex);
    auto lines = readLines(kSessions);
    vector<string> kept;
    for (const auto& line : lines) {
        auto f = splitLine(line);
        if (f.size() < 4) throw runtime_error("会话文件字段不足");
        if (parseInteger(f[3], "expires") > now) kept.push_back(line);
    }
    writeLines(kSessions, kept);
}

void Dao::createSession(const string& tokenHash, const string& personId, bool admin,
                        long long expires) {
    lock_guard<mutex> guard(dbMutex);
    long long now = chrono::duration_cast<chrono::seconds>(
                        chrono::system_clock::now().time_since_epoch())
                        .count();
    auto lines = readLines(kSessions);
    vector<string> kept;
    for (const auto& line : lines) {
        auto f = splitLine(line);
        if (f.size() < 4) throw runtime_error("会话文件字段不足");
        if (parseInteger(f[3], "expires") > now) kept.push_back(line);
    }
    kept.push_back(escapeField(tokenHash) + "|" + escapeField(personId) + "|" +
                   (admin ? "1" : "0") + "|" + to_string(expires));
    writeLines(kSessions, kept);
}

bool Dao::findSession(const string& tokenHash, SessionRow& out) {
    lock_guard<mutex> guard(dbMutex);
    long long now = chrono::duration_cast<chrono::seconds>(
                        chrono::system_clock::now().time_since_epoch())
                        .count();
    for (const auto& line : readLines(kSessions)) {
        auto f = splitLine(line);
        if (f.size() < 4) throw runtime_error("会话文件字段不足");
        if (f[0] != tokenHash) continue;
        long long expires = parseInteger(f[3], "expires");
        if (expires <= now) continue;
        out = {f[0], f[1], parseInteger(f[2], "is_admin") != 0, expires};
        return true;
    }
    return false;
}

void Dao::deleteSession(const string& tokenHash) {
    lock_guard<mutex> guard(dbMutex);
    auto lines = readLines(kSessions);
    vector<string> kept;
    for (const auto& line : lines) {
        auto f = splitLine(line);
        if (!f.empty() && f[0] == tokenHash) continue;
        kept.push_back(line);
    }
    writeLines(kSessions, kept);
}

void Dao::deleteSessionsForPerson(const string& personId) {
    lock_guard<mutex> guard(dbMutex);
    auto lines = readLines(kSessions);
    vector<string> kept;
    for (const auto& line : lines) {
        auto f = splitLine(line);
        if (f.size() >= 2 && f[1] == personId) continue;
        kept.push_back(line);
    }
    writeLines(kSessions, kept);
}

void Dao::deleteAdminSessions() {
    lock_guard<mutex> guard(dbMutex);
    auto lines = readLines(kSessions);
    vector<string> kept;
    for (const auto& line : lines) {
        auto f = splitLine(line);
        if (f.size() >= 3 && parseInteger(f[2], "is_admin") != 0) continue;
        kept.push_back(line);
    }
    writeLines(kSessions, kept);
}

vector<Dao::CourseRow> Dao::courses() {
    lock_guard<mutex> guard(dbMutex);
    vector<CourseRow> result;
    for (const auto& line : readLines(kCourses)) {
        auto f = splitLine(line);
        if (f.size() < 4) throw runtime_error("课程文件字段不足");
        result.push_back({f[0], f[1], parseInteger(f[2], "credit_hundredths"), f[3]});
    }
    return result;
}

bool Dao::findCourse(const string& id, CourseRow& out) {
    lock_guard<mutex> guard(dbMutex);
    for (const auto& line : readLines(kCourses)) {
        auto f = splitLine(line);
        if (f.size() < 4) throw runtime_error("课程文件字段不足");
        if (f[0] == id) {
            out = {f[0], f[1], parseInteger(f[2], "credit_hundredths"), f[3]};
            return true;
        }
    }
    return false;
}

bool Dao::saveCourse(const CourseRow& course, bool update) {
    lock_guard<mutex> guard(dbMutex);
    auto lines = readLines(kCourses);
    size_t index = lines.size();
    for (size_t i = 0; i < lines.size(); ++i) {
        auto f = splitLine(lines[i]);
        if (!f.empty() && f[0] == course.id) index = i;
    }
    if (update && index == lines.size()) return false;
    if (!update && index != lines.size()) throw DaoDuplicateError("Course exists");
    string line = escapeField(course.id) + "|" + escapeField(course.name) + "|" +
                  to_string(course.creditHundredths) + "|" + escapeField(course.teacherId);
    if (index == lines.size()) lines.push_back(line);
    else lines[index] = line;
    writeLines(kCourses, lines);
    return true;
}

bool Dao::removeCourse(const string& id) {
    lock_guard<mutex> guard(dbMutex);
    auto lines = readLines(kCourses);
    vector<string> kept;
    bool changed = false;
    for (const auto& line : lines) {
        auto f = splitLine(line);
        if (!f.empty() && f[0] == id) { changed = true; continue; }
        kept.push_back(line);
    }
    if (changed) writeLines(kCourses, kept);
    auto grades = readLines(kGrades);
    vector<string> gradeLines;
    for (const auto& line : grades) {
        auto f = splitLine(line);
        if (!f.empty() && f[0] == id) continue;
        gradeLines.push_back(line);
    }
    writeLines(kGrades, gradeLines);
    return changed;
}

vector<Dao::GradeRow> Dao::gradesForCourse(const string& courseId) {
    lock_guard<mutex> guard(dbMutex);
    vector<GradeRow> result;
    for (const auto& line : readLines(kGrades)) {
        auto f = splitLine(line);
        if (f.size() < 3) throw runtime_error("成绩文件字段不足");
        if (f[0] == courseId)
            result.push_back({f[0], f[1], parseInteger(f[2], "score_hundredths")});
    }
    return result;
}

void Dao::saveGrade(const string& courseId, const string& studentId, long long hundredths) {
    lock_guard<mutex> guard(dbMutex);
    auto lines = readLines(kGrades);
    size_t index = lines.size();
    for (size_t i = 0; i < lines.size(); ++i) {
        auto f = splitLine(lines[i]);
        if (f.size() >= 2 && f[0] == courseId && f[1] == studentId) index = i;
    }
    string line = escapeField(courseId) + "|" + escapeField(studentId) + "|" +
                  to_string(hundredths);
    if (index == lines.size()) lines.push_back(line);
    else lines[index] = line;
    writeLines(kGrades, lines);
}

bool Dao::removeGrade(const string& courseId, const string& studentId) {
    lock_guard<mutex> guard(dbMutex);
    auto lines = readLines(kGrades);
    vector<string> kept;
    bool changed = false;
    for (const auto& line : lines) {
        auto f = splitLine(line);
        if (f.size() >= 2 && f[0] == courseId && f[1] == studentId) { changed = true; continue; }
        kept.push_back(line);
    }
    if (changed) writeLines(kGrades, kept);
    return changed;
}

void Dao::registerPerson(Person& person, const string& salt, const string& hash,
                         long long iterations) {
    lock_guard<mutex> guard(dbMutex);
    auto people = readLines(kPeople);
    for (const auto& line : people) {
        unique_ptr<Person> existing(personFromLine(line));
        if (existing->getId() == person.getId())
            throw DaoDuplicateError("Personnel ID already exists");
    }
    auto accountsLines = readLines(kAccounts);
    for (const auto& line : accountsLines) {
        auto f = splitLine(line);
        if (!f.empty() && f[0] == person.getId()) throw DaoDuplicateError("Account exists");
    }
    people.push_back(personToLine(person));
    accountsLines.push_back(escapeField(person.getId()) + "|" + escapeField(salt) + "|" +
                            escapeField(hash) + "|" + to_string(iterations));
    writeLines(kPeople, people);
    writeLines(kAccounts, accountsLines);
}

void Dao::changePassword(const string& id, const string& salt, const string& hash,
                         long long iterations) {
    lock_guard<mutex> guard(dbMutex);
    auto lines = readLines(kAccounts);
    bool found = false;
    for (auto& line : lines) {
        auto f = splitLine(line);
        if (!f.empty() && f[0] == id) {
            line = escapeField(id) + "|" + escapeField(salt) + "|" + escapeField(hash) + "|" +
                   to_string(iterations);
            found = true;
        }
    }
    if (!found) throw invalid_argument("账号不存在");
    writeLines(kAccounts, lines);

    auto sessions = readLines(kSessions);
    vector<string> kept;
    for (const auto& line : sessions) {
        auto f = splitLine(line);
        if (f.size() >= 2 && f[1] == id) continue;
        kept.push_back(line);
    }
    writeLines(kSessions, kept);
}

std::string Dao::exportText() {
    lock_guard<mutex> guard(dbMutex);
    auto timestamp = chrono::duration_cast<chrono::seconds>(
                         chrono::system_clock::now().time_since_epoch())
                         .count();
    const string divider = "========================================================";
    const string thin = "--------------------------------------------------------";
    auto peopleLines = readLines(kPeople);
    auto accountLines = readLines(kAccounts);
    auto courseLines = readLines(kCourses);
    auto gradeLines = readLines(kGrades);

    std::string out = divider + "\n";
    out += "  学校人员信息管理系统 · 数据备份\n";
    out += divider + "\n";
    out += "导出时间: " + formatTimestamp(timestamp) + "\n";
    out += "数据统计: 人员 " + to_string(peopleLines.size()) + " 条 | 账号 " +
           to_string(accountLines.size()) + " 条 | 课程 " + to_string(courseLines.size()) +
           " 门 | 成绩 " + to_string(gradeLines.size()) + " 条\n\n";

    auto title = [&](const string& name, size_t count) {
        out += divider + "\n【" + name + "】 共 " + to_string(count) + " 条\n" + divider + "\n";
    };
    auto empty = [&] { out += "（暂无记录）\n\n"; };

    title("人员档案", peopleLines.size());
    if (peopleLines.empty()) {
        empty();
    } else {
        int index = 0;
        for (const auto& line : peopleLines) {
            unique_ptr<Person> person(personFromLine(line));
            const auto* graduate = dynamic_cast<const GraduateStudent*>(person.get());
            const auto* teacher = dynamic_cast<const Teacher*>(person.get());
            const auto* admin = dynamic_cast<const AdminStaff*>(person.get());
            const auto* student = dynamic_cast<const Student*>(person.get());
            const auto* worker = dynamic_cast<const Worker*>(person.get());
            out += thin + "\n";
            out += "人员 " + to_string(++index) + "\n";
            out += "  类别: " + person->getType() + "\n";
            out += "  编号: " + person->getId() + "\n";
            out += "  姓名: " + person->getName() + "\n";
            out += "  性别: " + person->getGender() + "\n";
            out += "  年龄: " + to_string(person->getAge()) + "\n";
            out += "  联系电话: " + (person->getPhone().empty() ? "—" : person->getPhone()) + "\n";
            if (graduate) {
                out += "  所属学院: " + graduate->getDepartment() + "\n";
                out += "  专业: " + graduate->getMajor() + "\n";
                out += "  班级: " + graduate->getClassName() + "\n";
                out += "  入学年份: " + to_string(graduate->getAdmissionYear()) + "\n";
                out += "  研究方向: " + graduate->getResearchDirection() + "\n";
                out += "  导师: " + graduate->getSupervisor() + "\n";
            } else if (teacher) {
                out += "  所属院系: " + teacher->getDepartment() + "\n";
                out += "  职称: " + teacher->getTitle() + "\n";
                out += "  工资: " + formatDouble(teacher->getSalary()) + "\n";
            } else if (admin) {
                out += "  所属部门: " + admin->getDepartment() + "\n";
                out += "  职务: " + admin->getPosition() + "\n";
                out += "  工资: " + formatDouble(admin->getSalary()) + "\n";
            } else if (student) {
                out += "  所属学院: " + student->getDepartment() + "\n";
                out += "  专业: " + student->getMajor() + "\n";
                out += "  班级: " + student->getClassName() + "\n";
                out += "  入学年份: " + to_string(student->getAdmissionYear()) + "\n";
            } else if (worker) {
                out += "  所属部门: " + worker->getDepartment() + "\n";
                out += "  岗位: " + worker->getJob() + "\n";
                out += "  工资: " + formatDouble(worker->getSalary()) + "\n";
            }
            out += "\n";
        }
    }

    title("登录账号", accountLines.size());
    if (accountLines.empty()) {
        empty();
    } else {
        int index = 0;
        for (const auto& line : accountLines) {
            auto f = splitLine(line);
            if (f.size() < 4) throw runtime_error("账号文件字段不足");
            out += thin + "\n";
            out += "账号 " + to_string(++index) + "\n";
            out += "  人员编号: " + f[0] + "\n";
            out += "  盐: " + f[1] + "\n";
            out += "  密码散列: " + f[2] + "\n";
            out += "  迭代次数: " + f[3] + "\n\n";
        }
    }

    title("课程", courseLines.size());
    if (courseLines.empty()) {
        empty();
    } else {
        int index = 0;
        for (const auto& line : courseLines) {
            auto f = splitLine(line);
            if (f.size() < 4) throw runtime_error("课程文件字段不足");
            out += thin + "\n";
            out += "课程 " + to_string(++index) + "\n";
            out += "  课程编号: " + f[0] + "\n";
            out += "  课程名称: " + f[1] + "\n";
            out += "  学分: " + formatDouble(parseInteger(f[2], "credit_hundredths") / 100.0) + "\n";
            out += "  授课人员编号: " + (f[3].empty() ? "—" : f[3]) + "\n\n";
        }
    }

    title("成绩", gradeLines.size());
    if (gradeLines.empty()) {
        empty();
    } else {
        for (const auto& line : gradeLines) {
            auto f = splitLine(line);
            if (f.size() < 3) throw runtime_error("成绩文件字段不足");
            out += "  " + f[0] + " | 学号 " + f[1] + " | 成绩 " +
                   formatDouble(parseInteger(f[2], "score_hundredths") / 100.0) + "\n";
        }
        out += "\n";
    }
    out += divider + "\n";
    out += "备份说明: 本文件为纯文本备份，可直接编辑和存档；密码仅保存散列，不包含明文。\n";
    return out;
}

nlohmann::json Dao::snapshot() {
    lock_guard<mutex> guard(dbMutex);
    using nlohmann::json;
    json result = {{"format", "school-personnel-backup"},
                   {"version", 1},
                   {"exportedAt", chrono::duration_cast<chrono::seconds>(
                                       chrono::system_clock::now().time_since_epoch())
                                       .count()}};
    json people = json::array();
    for (const auto& line : readLines(kPeople)) {
        unique_ptr<Person> person(personFromLine(line));
        const auto* graduate = dynamic_cast<const GraduateStudent*>(person.get());
        const auto* teacher = dynamic_cast<const Teacher*>(person.get());
        const auto* admin = dynamic_cast<const AdminStaff*>(person.get());
        const auto* student = dynamic_cast<const Student*>(person.get());
        const auto* worker = dynamic_cast<const Worker*>(person.get());
        string type = graduate ? "Graduate" : teacher ? "Teacher" : admin ? "Admin"
                     : student ? "Student" : "Worker";
        string department = graduate ? graduate->getDepartment()
                          : teacher ? teacher->getDepartment()
                          : admin ? admin->getDepartment()
                          : student ? student->getDepartment()
                          : worker->getDepartment();
        people.push_back({{"type", type},
                          {"id", person->getId()},
                          {"name", person->getName()},
                          {"gender", person->getGender()},
                          {"age", person->getAge()},
                          {"phone", person->getPhone()},
                          {"department", department},
                          {"title", teacher && !graduate ? teacher->getTitle() : ""},
                          {"position", admin ? admin->getPosition() : ""},
                          {"salary", person->getSalary()},
                          {"major", student ? student->getMajor() : ""},
                          {"class_name", student ? student->getClassName() : ""},
                          {"admission_year", student ? student->getAdmissionYear() : 0},
                          {"job", worker ? worker->getJob() : ""},
                          {"research_direction", graduate ? graduate->getResearchDirection() : ""},
                          {"supervisor", graduate ? graduate->getSupervisor() : ""}});
    }
    result["people"] = people;

    json accounts = json::array();
    for (const auto& line : readLines(kAccounts)) {
        auto f = splitLine(line);
        if (f.size() < 4) throw runtime_error("账号文件字段不足");
        accounts.push_back({{"person_id", f[0]},
                            {"salt", f[1]},
                            {"password_hash", f[2]},
                            {"iterations", parseInteger(f[3], "iterations")}});
    }
    result["accounts"] = accounts;

    json courses = json::array();
    for (const auto& line : readLines(kCourses)) {
        auto f = splitLine(line);
        if (f.size() < 4) throw runtime_error("课程文件字段不足");
        courses.push_back({{"id", f[0]},
                           {"name", f[1]},
                           {"credit_hundredths", parseInteger(f[2], "credit_hundredths")},
                           {"teacher_id", f[3]}});
    }
    result["courses"] = courses;

    json grades = json::array();
    for (const auto& line : readLines(kGrades)) {
        auto f = splitLine(line);
        if (f.size() < 3) throw runtime_error("成绩文件字段不足");
        grades.push_back({{"course_id", f[0]},
                          {"student_id", f[1]},
                          {"score_hundredths", parseInteger(f[2], "score_hundredths")}});
    }
    result["grades"] = grades;
    return result;
}
