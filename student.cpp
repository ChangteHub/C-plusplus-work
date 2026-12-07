#include "student.h"
#include "utils.h"
#include <iomanip>

// 构造函数：初始化公共身份与学生专属字段
Student::Student(string id, string name, string gender, int age, string phone,
                 string department, string major, string className, int admissionYear)
    : Person(id, name, gender, age, phone), department(department), major(major),
      className(className), admissionYear(admissionYear) {}

// 录入学生信息：先录公共字段，再录学院、专业、班级和入学年份
void Student::input() {
    inputBase("学号");
    cout << "所属学院: "; cin >> department;
    cout << "专业: "; cin >> major;
    cout << "班级: "; cin >> className;
    admissionYear = readInt("入学年份: ");
}

// 显示完整学生档案
void Student::display() const {
    cout << "----------------------------------------\n"
         << "人员类别: " << getType() << "\n学号: " << id << "\n姓名: " << name
         << "\n性别: " << gender << "\n年龄: " << age << "\n联系电话: " << phone
         << "\n所属学院: " << department << "\n专业: " << major
         << "\n班级: " << className << "\n入学年份: " << admissionYear
         << "\n----------------------------------------\n";
}

// 表格行：公共列之后追加学院、专业、班级与入学年份
void Student::displayRow() const {
    Person::displayRow();
    cout << left << setw(18) << department << setw(12) << major << setw(12) << "—"
         << "  " << className << " / " << admissionYear << "年入学";
}

// 保存为一行文本：Student|学号|姓名|性别|年龄|电话|学院|专业|班级|入学年份
void Student::save(ostream& os) const {
    os << "Student|" << id << '|' << name << '|' << gender << '|' << age << '|'
       << phone << '|' << department << '|' << major << '|' << className
       << '|' << admissionYear << '\n';
}

// 本科生构造函数：复用 Student 的初始化逻辑，仅类别不同
Undergraduate::Undergraduate(string id, string name, string gender, int age, string phone,
    string department, string major, string className, int admissionYear)
    : Person(id, name, gender, age, phone),
      Student(id, name, gender, age, phone, department, major, className, admissionYear) {}
