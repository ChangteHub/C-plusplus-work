#include "graduate.h"
// 最派生类构造函数：直接初始化虚基类 Person，并同步两父类的部门字段
GraduateStudent::GraduateStudent(string id, string name, string gender, int age, string phone,
                                 string department, string major, string className,
                                 int admissionYear, string researchDirection, string supervisor)
    : Person(id, name, gender, age, phone),
      Teacher(id, name, gender, age, phone, department, "研究助教", 0),
      Student(id, name, gender, age, phone, department, major, className, admissionYear),
      researchDirection(researchDirection), supervisor(supervisor) {}
// 录入研究生信息：复用学生录入，再补充研究方向和导师
void GraduateStudent::input() {
    Student::input();
    Teacher::setDepartment(Student::getDepartment());
    std::cout << "研究方向: ";
    std::cin >> researchDirection;
    std::cout << "导师: ";
    std::cin >> supervisor;
}
// 显示研究生档案：学生信息 + 研究方向与导师
void GraduateStudent::display() const {
    Student::display();
    std::cout << "研究方向: " << researchDirection << "\n导师: " << supervisor << '\n';
}
// 表格行：学生列之后追加研究方向与导师
void GraduateStudent::displayRow() const {
    Student::displayRow();
    std::cout << " / " << researchDirection << " / 导师 " << supervisor;
}
// 保存为一行文本：Graduate|…|研究方向|导师
void GraduateStudent::save(ostream &os) const {
    os << "Graduate|" << id << '|' << name << '|' << gender << '|' << age << '|' << phone << '|'
       << getDepartment() << '|' << getMajor() << '|' << getClassName() << '|' << getAdmissionYear()
       << '|' << researchDirection << '|' << supervisor << '\n';
}
