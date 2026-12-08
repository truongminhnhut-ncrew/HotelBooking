// Common.h - Các thành phần dùng chung: ngoại lệ, interface, tiện ích, Date, DateTime, Money
#pragma once
#if defined(_MSC_VER) && !defined(_CRT_SECURE_NO_WARNINGS)
#define _CRT_SECURE_NO_WARNINGS  // tránh lỗi C4996 với localtime/sscanf trên Visual Studio
#endif
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

// ===== Ngoại lệ nghiệp vụ: mọi lỗi người dùng gây ra đều ném HotelException =====
class HotelException : public std::runtime_error {
public:
    explicit HotelException(const std::string& msg) : std::runtime_error(msg) {}
};

// ===== Interface (lớp trừu tượng thuần ảo): đối tượng có thể ghi ra file =====
class ISerializable {
public:
    virtual ~ISerializable() = default;
    virtual std::string serialize() const = 0;
};

// ===== Hàm tiện ích xử lý chuỗi =====
namespace util {
inline std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> parts;
    std::string cur;
    for (char c : s) {
        if (c == sep) { parts.push_back(cur); cur.clear(); }
        else cur += c;
    }
    parts.push_back(cur);  // giữ cả trường rỗng ở cuối
    return parts;
}
inline std::string trim(const std::string& s) {
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}
// Dấu '|' là ký tự phân cách trong file nên phải loại khỏi dữ liệu người dùng nhập
inline std::string sanitize(std::string s) {
    for (char& c : s) if (c == '|' || c == '\n' || c == '\r') c = ' ';
    return s;
}
inline bool allDigits(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}
// Độ rộng hiển thị của chuỗi UTF-8 (đếm ký tự, không đếm byte) để căn cột tiếng Việt
inline size_t displayWidth(const std::string& s) {
    size_t w = 0;
    for (unsigned char c : s) if ((c & 0xC0) != 0x80) ++w;
    return w;
}
inline std::string padRight(const std::string& s, size_t width) {
    size_t w = displayWidth(s);
    return w >= width ? s : s + std::string(width - w, ' ');
}
inline std::string padLeft(const std::string& s, size_t width) {
    size_t w = displayWidth(s);
    return w >= width ? s : std::string(width - w, ' ') + s;
}
}  // namespace util

// ===== Date: ngày dương lịch, lưu bằng "số ngày kể từ 01/01/1970" =====
// Quá tải toán tử: + (cộng ngày), - (trừ ngày / khoảng cách giữa 2 ngày), so sánh, <<, >>
class Date {
private:
    int days_;

    static int toDays(int y, int m, int d) {
        y -= (m <= 2) ? 1 : 0;
        const int era = (y >= 0 ? y : y - 399) / 400;
        const int yoe = y - era * 400;
        const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
        const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
        return era * 146097 + doe - 719468;
    }
    void toCivil(int& y, int& m, int& d) const {
        const int z = days_ + 719468;
        const int era = (z >= 0 ? z : z - 146096) / 146097;
        const int doe = z - era * 146097;
        const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
        y = yoe + era * 400;
        const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
        const int mp = (5 * doy + 2) / 153;
        d = doy - (153 * mp + 2) / 5 + 1;
        m = mp < 10 ? mp + 3 : mp - 9;
        y += (m <= 2) ? 1 : 0;
    }

public:
    Date() : days_(0) {}
    Date(int day, int month, int year) : days_(toDays(year, month, day)) {}
    static Date fromDays(int days) { Date x; x.days_ = days; return x; }
    static Date today() {
        std::time_t t = std::time(nullptr);
        std::tm* lt = std::localtime(&t);
        return Date(lt->tm_mday, lt->tm_mon + 1, lt->tm_year + 1900);
    }
    // Đọc chuỗi "dd/mm/yyyy"; trả về false nếu sai định dạng hoặc ngày không tồn tại (vd 31/02)
    static bool parse(const std::string& s, Date& out) {
        int d, m, y;
        char c1, c2;
        std::istringstream is(s);
        if (!(is >> d >> c1 >> m >> c2 >> y) || c1 != '/' || c2 != '/') return false;
        std::string rest;
        if (is >> rest) return false;
        if (y < 1970 || y > 2200 || m < 1 || m > 12 || d < 1 || d > 31) return false;
        Date t(d, m, y);
        if (t.day() != d || t.month() != m) return false;
        out = t;
        return true;
    }

    int day() const { int y, m, d; toCivil(y, m, d); return d; }
    int month() const { int y, m, d; toCivil(y, m, d); return m; }
    int year() const { int y, m, d; toCivil(y, m, d); return y; }
    std::string toString() const {
        std::ostringstream os;
        os << std::setfill('0') << std::setw(2) << day() << '/' << std::setw(2) << month() << '/' << std::setw(4) << year();
        return os.str();
    }

    Date operator+(int n) const { return fromDays(days_ + n); }
    Date operator-(int n) const { return fromDays(days_ - n); }
    int operator-(const Date& o) const { return days_ - o.days_; }  // số đêm giữa 2 ngày
    bool operator<(const Date& o) const { return days_ < o.days_; }
    bool operator>(const Date& o) const { return days_ > o.days_; }
    bool operator<=(const Date& o) const { return days_ <= o.days_; }
    bool operator>=(const Date& o) const { return days_ >= o.days_; }
    bool operator==(const Date& o) const { return days_ == o.days_; }
    bool operator!=(const Date& o) const { return days_ != o.days_; }

    friend std::ostream& operator<<(std::ostream& os, const Date& d) { return os << d.toString(); }
    friend std::istream& operator>>(std::istream& is, Date& d) {
        std::string s;
        is >> s;
        if (!Date::parse(s, d)) is.setstate(std::ios::failbit);
        return is;
    }
};

// ===== DateTime: thời điểm check-in / check-out thực tế (ngày + giờ:phút) =====
class DateTime {
private:
    Date date_;
    int minutes_;  // số phút từ 00:00; -1 nghĩa là "chưa có"

public:
    DateTime() : minutes_(-1) {}
    DateTime(const Date& d, int hour, int minute) : date_(d), minutes_(hour * 60 + minute) {}
    // Ngày lấy theo "ngày hệ thống" của khách sạn, giờ lấy theo đồng hồ máy
    static DateTime at(const Date& d) {
        std::time_t t = std::time(nullptr);
        std::tm* lt = std::localtime(&t);
        return DateTime(d, lt->tm_hour, lt->tm_min);
    }
    bool isSet() const { return minutes_ >= 0; }
    const Date& date() const { return date_; }
    std::string toString() const {
        if (!isSet()) return "-";
        std::ostringstream os;
        os << date_.toString() << ' ' << std::setfill('0') << std::setw(2) << minutes_ / 60 << ':' << std::setw(2) << minutes_ % 60;
        return os.str();
    }
    static DateTime fromString(const std::string& s) {
        size_t sp = s.find(' ');
        if (s == "-" || sp == std::string::npos) return DateTime();
        Date d;
        int h = 0, m = 0;
        if (!Date::parse(s.substr(0, sp), d) || std::sscanf(s.c_str() + sp + 1, "%d:%d", &h, &m) != 2)
            throw HotelException("Thời gian không hợp lệ: " + s);
        return DateTime(d, h, m);
    }
};

// ===== Money: số tiền VND; quá tải + - * += so sánh và << (có dấu chấm ngăn cách) =====
class Money {
private:
    long long vnd_;

public:
    Money(long long v = 0) : vnd_(v) {}
    long long amount() const { return vnd_; }

    Money operator+(const Money& o) const { return Money(vnd_ + o.vnd_); }
    Money operator-(const Money& o) const { return Money(vnd_ - o.vnd_); }
    Money operator-() const { return Money(-vnd_); }
    Money operator*(double k) const { return Money(std::llround(static_cast<double>(vnd_) * k)); }
    Money& operator+=(const Money& o) { vnd_ += o.vnd_; return *this; }
    bool operator<(const Money& o) const { return vnd_ < o.vnd_; }
    bool operator==(const Money& o) const { return vnd_ == o.vnd_; }

    std::string str() const {
        std::string digits = std::to_string(std::llabs(vnd_));
        for (int i = static_cast<int>(digits.size()) - 3; i > 0; i -= 3) digits.insert(static_cast<size_t>(i), ".");
        return std::string(vnd_ < 0 ? "-" : "") + digits + " VND";
    }
    friend std::ostream& operator<<(std::ostream& os, const Money& m) { return os << m.str(); }
};
