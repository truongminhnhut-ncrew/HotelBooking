// HotelMap.h - Vẽ sơ đồ khách sạn theo từng tầng, hiển thị tình trạng phòng vào một ngày bất kỳ
#pragma once
#include <functional>
#include <map>
#include "Hotel.h"

class HotelMap {
private:
    const Hotel& hotel_;

    static char symbol(RoomStatus s) {
        switch (s) {
            case RoomStatus::Available: return '.';
            case RoomStatus::Reserved: return 'R';
            case RoomStatus::Occupied: return '#';
            case RoomStatus::Maintenance: return 'X';
        }
        return '?';
    }

public:
    explicit HotelMap(const Hotel& hotel) : hotel_(hotel) {}

    void print(std::ostream& os, const Date& date) const {
        // map với std::greater: duyệt từ tầng cao xuống tầng thấp như nhìn mặt cắt tòa nhà
        std::map<int, std::vector<const Room*>, std::greater<int>> floors;
        int counts[4] = {0, 0, 0, 0};
        for (const auto& r : hotel_.rooms()) floors[r->floor()].push_back(r.get());

        os << "\n=== SƠ ĐỒ " << hotel_.name() << " - ngày " << date << " ===\n";
        for (const auto& kv : floors) {
            os << "Tầng " << kv.first << " | ";
            for (const Room* r : kv.second) {
                RoomStatus st = hotel_.statusOn(*r, date);
                ++counts[static_cast<int>(st)];
                os << "[" << r->number() << " " << r->shortCode() << " " << symbol(st) << "] ";
            }
            os << "\n";
        }
        os << "\nChú thích: .=Trống  R=Đã đặt  #=Đang ở  X=Bảo trì\n"
           << "Mã phòng : S/V = Standard/VIP, 1/2 = giường đơn/đôi (vd V2 = VIP giường đôi)\n"
           << "Thống kê : Trống " << counts[0] << " | Đã đặt " << counts[1] << " | Đang ở " << counts[2] << " | Bảo trì " << counts[3] << "\n";
    }
};
