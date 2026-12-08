// Person.h - Lớp trừu tượng Person và các lớp dẫn xuất Customer, Staff
#pragma once
#include "Common.h"

// ===== Person: LỚP TRỪU TƯỢNG #1 (có phương thức thuần ảo role()) =====
// Đóng gói: thuộc tính private, truy cập qua getter/setter có kiểm tra hợp lệ
class Person {
private:
    int id_;
    std::string name_;
    std::string phone_;
    std::string email_;

public:
    Person(int id, const std::string& name, const std::string& phone, const std::string& email) : id_(id) {
        setName(name);
        setPhone(phone);
        setEmail(email);
    }
    virtual ~Person() = default;

    int id() const { return id_; }
    const std::string& name() const { return name_; }
    const std::string& phone() const { return phone_; }
    const std::string& email() const { return email_; }

    void setName(const std::string& n) {
        std::string t = util::trim(util::sanitize(n));
        if (t.empty()) throw HotelException("Họ tên không được để trống.");
        name_ = t;
    }
    void setPhone(const std::string& p) {
        std::string t = util::trim(p);
        if (!util::allDigits(t) || t.size() < 9 || t.size() > 11)
            throw HotelException("Số điện thoại phải gồm 9-11 chữ số.");
        phone_ = t;
    }
    void setEmail(const std::string& e) {
        std::string t = util::trim(util::sanitize(e));
        if (t.size() < 5 || t.find('@') == std::string::npos) throw HotelException("Email không hợp lệ.");
        email_ = t;
    }

    virtual std::string role() const = 0;  // thuần ảo: lớp con bắt buộc phải ghi đè
    virtual void display(std::ostream& os) const {
        os << "[" << role() << "] KH" << id_ << " - " << name_ << " | SĐT: " << phone_ << " | Email: " << email_;
    }
    // Quá tải << : in đối tượng bất kỳ thuộc cây Person, gọi display() theo liên kết động
    friend std::ostream& operator<<(std::ostream& os, const Person& p) {
        p.display(os);
        return os;
    }
};

// ===== Customer: kế thừa Person + hiện thực interface ISerializable (đa kế thừa) =====
class Customer : public Person, public ISerializable {
private:
    std::string idCard_;
    int points_;

public:
    Customer(int id, const std::string& name, const std::string& phone, const std::string& email,
             const std::string& idCard, int points = 0)
        : Person(id, name, phone, email), points_(points < 0 ? 0 : points) {
        setIdCard(idCard);
    }
    const std::string& idCard() const { return idCard_; }
    int points() const { return points_; }
    void setIdCard(const std::string& c) {
        std::string t = util::trim(c);
        if (!util::allDigits(t) || t.size() < 9 || t.size() > 12) throw HotelException("CCCD/CMND phải gồm 9-12 chữ số.");
        idCard_ = t;
    }
    void addPoints(int p) { if (p > 0) points_ += p; }

    // Hạng thành viên (giống chương trình hội viên của Agoda/Booking)
    std::string tier() const {
        if (points_ >= 1000) return "Vàng";
        if (points_ >= 300) return "Bạc";
        return "Đồng";
    }
    double discountRate() const {
        if (points_ >= 1000) return 0.05;
        if (points_ >= 300) return 0.03;
        return 0.0;
    }

    std::string role() const override { return "Khách hàng"; }
    void display(std::ostream& os) const override {
        Person::display(os);
        os << " | CCCD: " << idCard_ << " | Hạng " << tier() << " (" << points_ << " điểm)";
    }
    std::string serialize() const override {
        return std::to_string(id()) + "|" + name() + "|" + phone() + "|" + email() + "|" + idCard_ + "|" + std::to_string(points_);
    }
    static Customer fromLine(const std::string& line) {
        auto f = util::split(line, '|');
        if (f.size() != 6) throw HotelException("Dòng khách hàng không hợp lệ.");
        return Customer(std::stoi(f[0]), f[1], f[2], f[3], f[4], std::stoi(f[5]));
    }
};

// ===== Staff: nhân viên/quản lý khách sạn =====
class Staff : public Person {
private:
    std::string position_;
    std::string password_;

public:
    Staff(int id, const std::string& name, const std::string& phone, const std::string& email,
          const std::string& position, const std::string& password)
        : Person(id, name, phone, email), position_(position), password_(password) {}
    bool authenticate(const std::string& pw) const { return pw == password_; }
    std::string role() const override { return position_; }
};
