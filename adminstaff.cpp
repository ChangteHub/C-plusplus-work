#include "adminstaff.h"
#include "utils.h"
#include <iomanip>

// 构造函数：初始化公共身份与行政人员专属字段
AdminStaff::AdminStaff(string id, string name, string gender, int age,
                       string phone, string department, string position,
                       double salary)
    : Person(id, name, gender, age, phone),
      department(department), position(position), salary(salary) {}

// 析构函数：无额外资源
AdminStaff::~AdminStaff() {}

// 录入行政人员信息：公共字段 + 部门、职务、工资
void AdminStaff::input() {
    inputBase();
    cout << "所属部门: ";
    cin >> department;
    cout << "职务: ";
    cin >> position;
    salary = readDouble("工资: ");
}

// 显示完整行政人员档案
void AdminStaff::display() const {
    cout << "----------------------------------------\n";
    cout << "人员类别: " << getType() << "\n";
    cout << "工号: " << id << "\n";
    cout << "姓名: " << name << "\n";
    cout << "性别: " << gender << "\n";
    cout << "年龄: " << age << "\n";
    cout << "联系电话: " << phone << "\n";
    cout << "所属部门: " << department << "\n";
    cout << "职务: " << position << "\n";
    cout << "工资: " << fixed << setprecision(2) << salary << "\n";
    cout << "----------------------------------------\n";
}

// 表格行：公共列之后追加部门、职务和工资
void AdminStaff::displayRow() const {
    Person::displayRow();
    cout << left << setw(18) << department
         << setw(12) << position
         << setw(12) << fixed << setprecision(2) << salary;
}

// 保存为一行文本：Admin|…|部门|职务|工资
void AdminStaff::save(ostream& os) const {
    os << "Admin|" << id << "|" << name << "|" << gender << "|"
       << age << "|" << phone << "|" << department << "|" << position
       << "|" << salary << "\n";
}
