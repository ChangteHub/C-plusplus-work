#include "teacher.h"
#include "utils.h"
#include <iomanip>

// 构造函数：初始化公共身份与教师专属字段
Teacher::Teacher(string id, string name, string gender, int age, string phone,
                 string department, string title, double salary)
    : Person(id, name, gender, age, phone),
      department(department), title(title), salary(salary) {}

// 析构函数：无额外资源，保留显式定义以配合虚析构
Teacher::~Teacher() {}

// 录入教师信息：先录公共字段，再录院系、职称和工资
void Teacher::input() {
    inputBase();
    cout << "所属院系: ";
    cin >> department;
    cout << "职称: ";
    cin >> title;
    salary = readDouble("工资: ");
}

// 显示完整教师档案
void Teacher::display() const {
    cout << "----------------------------------------\n";
    cout << "人员类别: " << getType() << "\n";
    cout << "工号: " << id << "\n";
    cout << "姓名: " << name << "\n";
    cout << "性别: " << gender << "\n";
    cout << "年龄: " << age << "\n";
    cout << "联系电话: " << phone << "\n";
    cout << "所属院系: " << department << "\n";
    cout << "职称: " << title << "\n";
    cout << "工资: " << fixed << setprecision(2) << salary << "\n";
    cout << "----------------------------------------\n";
}

// 表格行：公共列之后追加院系、职称和工资
void Teacher::displayRow() const {
    Person::displayRow();
    cout << left << setw(18) << department
         << setw(12) << title
         << setw(12) << fixed << setprecision(2) << salary;
}

// 保存为一行文本：Teacher|工号|姓名|…|院系|职称|工资
void Teacher::save(ostream& os) const {
    os << "Teacher|" << id << "|" << name << "|" << gender << "|"
       << age << "|" << phone << "|" << department << "|" << title
       << "|" << salary << "\n";
}
