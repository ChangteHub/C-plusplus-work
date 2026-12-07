#include "person.h"
#include "utils.h"
#include <iomanip>

// 构造函数：用初始化列表保存公共身份字段，并让存活对象计数加一
Person::Person(string id, string name, string gender, int age, string phone)
    : id(id), name(name), gender(gender), age(age), phone(phone) { ++liveCount; }

// 静态数据成员在类外定义并初始化；原子类型保证多线程计数安全
atomic<int> Person::liveCount{0};
// 复制构造函数：逐成员复制公共资料，并使存活对象计数加一
Person::Person(const Person& other)
    : id(other.id), name(other.name), gender(other.gender), age(other.age), phone(other.phone) { ++liveCount; }
// 虚析构函数：通过基类指针销毁派生对象时，对象计数正确减一
Person::~Person() { --liveCount; }
// 友元输出运算符：可读取 protected 字段，并调用虚函数得到真实类别
ostream& operator<<(ostream& os, const Person& person) {
    return os << person.getType() << " " << person.id << " " << person.name
              << " " << person.gender << " " << person.age << "岁";
}

// 录入基类字段
// 录入公共字段；idLabel 用于区分工号与学号两种提示
void Person::inputBase(const string& idLabel) {
    cout << idLabel << ": ";
    cin >> id;
    cout << "姓名: ";
    cin >> name;
    cout << "性别: ";
    cin >> gender;
    age = readInt("年龄: ");
    cout << "联系电话: ";
    cin >> phone;
}

// 表格中的一行（基类公共字段 + 类别）
// 输出表格中的公共列，派生类在此基础上追加专属列
void Person::displayRow() const {
    cout << left << setw(16) << getType()
         << setw(12) << id
         << setw(12) << name
         << setw(8) << gender
         << setw(6) << age
         << setw(16) << phone;
}
