// Room.h - Lớp trừu tượng Room, hai lớp dẫn xuất StandardRoom / VipRoom và RoomFactory
#pragma once
#include <memory>
#include "Common.h"

enum class BedType { Single, Double };
enum class RoomStatus { Available, Reserved, Occupied, Maintenance };

// ===== Room: LỚP TRỪU TƯỢNG #2 =====
// Thiết kế: "hạng phòng" (Standard/VIP) dùng KẾ THỪA vì hành vi tính tiền khác nhau;
//           "loại giường" (đơn/đôi) dùng THUỘC TÍNH enum để tránh bùng nổ 4 lớp con.
class Room : public ISerializable {
private:
    int number_;
    int floor_;
    BedType bed_;
    Money basePrice_;
    bool maintenance_;

public:
    Room(int number, int floor, BedType bed, const Money& basePrice)
        : number_(number), floor_(floor), bed_(bed), basePrice_(0), maintenance_(false) {
        if (number <= 0 || floor <= 0) throw HotelException("Số phòng và tầng phải là số dương.");
        setBasePrice(basePrice);
    }
    virtual ~Room() = default;

    int number() const { return number_; }
    int floor() const { return floor_; }
    BedType bed() const { return bed_; }
    const Money& basePrice() const { return basePrice_; }
    bool isUnderMaintenance() const { return maintenance_; }
    void setBasePrice(const Money& p) {
        if (p.amount() <= 0) throw HotelException("Giá phòng phải lớn hơn 0.");
        basePrice_ = p;
    }
    void setMaintenance(bool on) { maintenance_ = on; }
    std::string bedName() const { return bed_ == BedType::Double ? "Giường đôi" : "Giường đơn"; }

    // ---- Các phương thức thuần ảo: đa hình, mỗi hạng phòng tự định nghĩa ----
    virtual std::string tierName() const = 0;
    virtual std::string tierCode() const = 0;  // "STD" hoặc "VIP" (dùng khi lưu file)
    virtual std::string amenities() const = 0;
    virtual Money calculateCharge(int nights) const = 0;
    // ---- Phương thức ảo có cài đặt mặc định, lớp con có thể ghi đè ----
    virtual int capacity() const { return bed_ == BedType::Double ? 2 : 1; }

    std::string shortCode() const { return std::string(tierCode().substr(0, 1)) + (bed_ == BedType::Double ? "2" : "1"); }

    std::string serialize() const override {
        return tierCode() + "|" + std::to_string(number_) + "|" + std::to_string(floor_) + "|" +
               (bed_ == BedType::Double ? "2" : "1") + "|" + std::to_string(basePrice_.amount()) + "|" + (maintenance_ ? "1" : "0");
    }
    bool operator==(const Room& o) const { return number_ == o.number_; }
    bool operator<(const Room& o) const { return number_ < o.number_; }
};

class StandardRoom : public Room {
public:
    using Room::Room;  // kế thừa constructor
    std::string tierName() const override { return "Standard"; }
    std::string tierCode() const override { return "STD"; }
    std::string amenities() const override { return "Wifi, TV, điều hòa, nước suối miễn phí"; }
    // Ở từ 7 đêm trở lên giảm 5%
    Money calculateCharge(int nights) const override {
        Money total = basePrice() * nights;
        return nights >= 7 ? total * 0.95 : total;
    }
};

class VipRoom : public Room {
public:
    using Room::Room;
    std::string tierName() const override { return "VIP"; }
    std::string tierCode() const override { return "VIP"; }
    std::string amenities() const override { return "Wifi, TV 55 inch, bồn tắm, minibar, phòng chờ VIP, trả phòng muộn"; }
    int capacity() const override { return Room::capacity() + 1; }  // ghi đè: có thêm giường phụ
    // Phụ thu dịch vụ VIP 10%
    Money calculateCharge(int nights) const override { return basePrice() * nights * 1.10; }
};

// ===== RoomFactory: tạo đúng loại phòng từ mã hạng (Factory Method) =====
class RoomFactory {
public:
    static Money defaultPrice(const std::string& tier, BedType bed) {
        bool dbl = (bed == BedType::Double);
        if (tier == "VIP") return Money(dbl ? 1500000 : 1000000);
        return Money(dbl ? 600000 : 400000);
    }
    static std::unique_ptr<Room> create(const std::string& tier, int number, int floor, BedType bed, const Money& price) {
        if (tier == "STD") return std::make_unique<StandardRoom>(number, floor, bed, price);
        if (tier == "VIP") return std::make_unique<VipRoom>(number, floor, bed, price);
        throw HotelException("Hạng phòng không hợp lệ: " + tier);
    }
    static std::unique_ptr<Room> fromLine(const std::string& line) {
        auto f = util::split(line, '|');
        if (f.size() != 6) throw HotelException("Dòng phòng không hợp lệ.");
        BedType bed = (f[3] == "2") ? BedType::Double : BedType::Single;
        auto room = create(f[0], std::stoi(f[1]), std::stoi(f[2]), bed, Money(std::stoll(f[4])));
        room->setMaintenance(f[5] == "1");
        return room;
    }
};
