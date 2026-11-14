#ifndef SCHOOL_ACADEMIC_H
#define SCHOOL_ACADEMIC_H
#include <string>
#include <utility>

// 函数模板：判断数值是否在闭区间内；年龄、工资、成绩等校验对 int、double 复用（实验十一）。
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
    // 前置 ++/--：成绩按 0.01 分上调/下调，先调整再返回自身（实验九）。
    Grade &operator++() {
        ++hundredths;
        return *this;
    }
    Grade &operator--() {
        --hundredths;
        return *this;
    }
    // 后置 ++/--：先返回调整前的成绩副本，再完成加减。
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
