#ifndef SCHOOL_ACADEMIC_H
#define SCHOOL_ACADEMIC_H
#include <string>
#include <utility>

// 函数模板：判断数值是否在闭区间内，年龄、成绩和工资校验共用同一份逻辑。
template <typename T> bool inRange(T value, T minValue, T maxValue) {
    return value >= minValue && value <= maxValue;
}

// 成绩用百分之一分的整数存储，避免浮点比较影响并列名次。
class Grade {
    std::string studentId;
    int hundredths;

  public:
    Grade(std::string id, int score) : studentId(std::move(id)), hundredths(score) {}
    const std::string &getStudentId() const { return studentId; }
    int getHundredths() const { return hundredths; }
    bool operator<(const Grade &other) const {
        return hundredths != other.hundredths ? hundredths > other.hundredths
                                              : studentId < other.studentId;
    }
    // 前置 ++/--：成绩按 0.01 分调整，先修改自身再返回引用，可连续运算。
    Grade &operator++() {
        ++hundredths;
        return *this;
    }
    Grade &operator--() {
        --hundredths;
        return *this;
    }
    // 后置 ++/--：先保存调整前的副本，再修改自身；形参 int 仅用于区分前置。
    Grade operator++(int) {
        Grade before(*this);
        ++hundredths;
        return before;
    }
    Grade operator--(int) {
        Grade before(*this);
        --hundredths;
        return before;
    }
};
#endif
