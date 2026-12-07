#include "worker.h"
#include "utils.h"
#include <iomanip>

// 构造函数：初始化公共身份与工作者专属字段
Worker::Worker(string id, string name, string gender, int age, string phone,
               string department, string job, double salary)
    : Person(id, name, gender, age, phone), department(department), job(job), salary(salary) {}

// 录入普通工作者信息：公共字段 + 部门、岗位、工资
void Worker::input() {
    inputBase();
    cout << "所属部门: "; cin >> department;
    cout << "岗位: "; cin >> job;
    salary = readDouble("工资: ");
}

// 显示完整工作者档案
void Worker::display() const {
    cout << "----------------------------------------\n"
         << "人员类别: 普通工作者\n工号: " << id << "\n姓名: " << name
         << "\n性别: " << gender << "\n年龄: " << age << "\n联系电话: " << phone
         << "\n所属部门: " << department << "\n岗位: " << job
         << "\n工资: " << fixed << setprecision(2) << salary
         << "\n----------------------------------------\n";
}

// 表格行：公共列之后追加部门、岗位和工资
void Worker::displayRow() const {
    Person::displayRow();
    cout << left << setw(18) << department << setw(12) << job
         << setw(12) << fixed << setprecision(2) << salary;
}

// 保存为一行文本：Worker|…|部门|岗位|工资
void Worker::save(ostream& os) const {
    os << "Worker|" << id << '|' << name << '|' << gender << '|' << age << '|'
       << phone << '|' << department << '|' << job << '|' << salary << '\n';
}
