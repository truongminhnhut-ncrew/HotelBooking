// main.cpp - Giao diện console: Console (nhập/xuất), CustomerPortal, AdminPortal, Application
// Phải đặt trước mọi #include: Visual Studio coi localtime/sscanf là "không an toàn" và báo lỗi C4996
#if defined(_MSC_VER) && !defined(_CRT_SECURE_NO_WARNINGS)
#define _CRT_SECURE_NO_WARNINGS
#endif
#if defined(_WIN32) && !defined(NOMINMAX)
#define NOMINMAX
#endif

#include <iterator>
#include "Hotel.h"
#include "HotelMap.h"

#ifdef _WIN32
#include <windows.h>
#endif

struct EndOfInput {};  // ném khi stdin đóng (Ctrl+D / Ctrl+Z) để thoát chương trình sạch sẽ

// ===== Console: các hàm nhập/xuất dùng chung, luôn kiểm tra dữ liệu người dùng nhập =====
class Console {
public:
    static std::string readLine(const std::string& prompt) {
        std::cout << prompt << std::flush;
        std::string s;
        if (!std::getline(std::cin, s)) throw EndOfInput();
        return util::trim(s);
    }
    static int readInt(const std::string& prompt, int lo, int hi) {
        while (true) {
            std::string s = readLine(prompt);
            try {
                size_t pos = 0;
                int v = std::stoi(s, &pos);
                if (pos == s.size() && v >= lo && v <= hi) return v;
            } catch (const std::exception&) {}
            std::cout << "  ! Vui lòng nhập số nguyên từ " << lo << " đến " << hi << ".\n";
        }
    }
    static Date readDate(const std::string& prompt) {
        while (true) {
            Date d;
            if (Date::parse(readLine(prompt), d)) return d;
            std::cout << "  ! Ngày không hợp lệ. Nhập theo dạng dd/mm/yyyy (vd 25/12/2026).\n";
        }
    }
    static bool confirm(const std::string& prompt) {
        while (true) {
            std::string s = readLine(prompt + " (y/n): ");
            if (s == "y" || s == "Y") return true;
            if (s == "n" || s == "N") return false;
        }
    }
    static void title(const std::string& t) { std::cout << "\n===== " << t << " =====\n"; }
    static std::string fmt1(double v) {
        std::ostringstream os;
        os << std::fixed << std::setprecision(1) << v;
        return os.str();
    }
    static void printBooking(const Hotel& h, const Booking& b) {
        const Room* r = h.findRoom(b.roomNumber());
        std::cout << " #" << util::padRight(std::to_string(b.id()), 4) << "Phòng " << b.roomNumber() << " ("
                  << (r ? r->tierName() : std::string("?")) << ") " << b.checkIn() << " -> " << b.checkOut() << " | "
                  << util::padRight(Booking::statusName(b.status()), 13) << "| vào: " << util::padRight(b.actualIn().toString(), 17)
                  << " ra: " << b.actualOut().toString();
        if (b.status() == BookingStatus::CheckedOut) std::cout << " | Đã trả " << b.totalPaid() << " (" << b.paymentMethod() << ")";
        std::cout << "\n";
    }
};

// ===== CustomerPortal: mọi thao tác dành cho khách hàng (tự phục vụ) =====
class CustomerPortal {
private:
    Hotel& hotel_;
    int customerId_;

    std::vector<const Booking*> myBookings(BookingStatus st) const {
        auto all = hotel_.bookingsOf(customerId_);
        std::vector<const Booking*> out;
        std::copy_if(all.begin(), all.end(), std::back_inserter(out), [st](const Booking* b) { return b->status() == st; });
        return out;
    }
    // In danh sách và cho khách chọn mã; chỉ chấp nhận mã nằm trong danh sách của chính khách đó
    int pickBooking(const std::vector<const Booking*>& list, const std::string& prompt) const {
        if (list.empty()) { std::cout << "  (Không có đặt phòng phù hợp)\n"; return 0; }
        for (const Booking* b : list) Console::printBooking(hotel_, *b);
        while (true) {
            int id = Console::readInt(prompt + " (0 = quay lại): ", 0, 1000000);
            if (id == 0) return 0;
            for (const Booking* b : list) if (b->id() == id) return id;
            std::cout << "  ! Mã không nằm trong danh sách trên.\n";
        }
    }

    void searchAndBook() {
        Console::title("TÌM & ĐẶT PHÒNG");
        SearchCriteria sc;
        sc.checkIn = Console::readDate("Ngày nhận phòng (dd/mm/yyyy): ");
        sc.checkOut = Console::readDate("Ngày trả phòng   (dd/mm/yyyy): ");
        if (sc.checkIn < hotel_.today()) throw HotelException("Ngày nhận phòng không được ở trong quá khứ (hôm nay là " + hotel_.today().toString() + ").");
        if (!(sc.checkIn < sc.checkOut)) throw HotelException("Ngày trả phòng phải sau ngày nhận phòng.");
        int nights = sc.checkOut - sc.checkIn;
        sc.guests = Console::readInt("Số khách (1-4): ", 1, 4);
        sc.tier = Console::readInt("Hạng phòng  [0=Tất cả, 1=Standard, 2=VIP]: ", 0, 2);
        sc.bed = Console::readInt("Loại giường [0=Tất cả, 1=Đơn, 2=Đôi]: ", 0, 2);

        auto found = hotel_.search(sc);
        if (found.empty()) { std::cout << "Rất tiếc, không còn phòng phù hợp. Hãy thử đổi ngày hoặc bộ lọc.\n"; return; }
        std::cout << "\nCó " << found.size() << " phòng phù hợp (sắp xếp theo giá tăng dần):\n"
                  << util::padRight("STT", 5) << util::padRight("Phòng", 7) << util::padRight("Hạng", 10) << util::padRight("Giường", 12)
                  << util::padRight("Khách", 7) << util::padRight("Giá/đêm", 16) << util::padRight("Tổng " + std::to_string(nights) + " đêm", 18) << "Đánh giá\n";
        for (size_t i = 0; i < found.size(); ++i) {
            const Room& r = *found[i];
            int cnt = 0;
            double rating = hotel_.roomRating(r.number(), cnt);
            std::string rs = cnt ? Console::fmt1(rating) + "/5 (" + std::to_string(cnt) + ")" : "chưa có";
            std::cout << util::padRight(std::to_string(i + 1), 5) << util::padRight(std::to_string(r.number()), 7)
                      << util::padRight(r.tierName(), 10) << util::padRight(r.bedName(), 12) << util::padRight(std::to_string(r.capacity()), 7)
                      << util::padRight(r.basePrice().str(), 16) << util::padRight(r.calculateCharge(nights).str(), 18) << rs << "\n";
        }
        int pick = Console::readInt("Chọn STT phòng muốn đặt (0 = quay lại): ", 0, static_cast<int>(found.size()));
        if (pick == 0) return;
        const Room& room = *found[static_cast<size_t>(pick - 1)];
        std::cout << "Tiện nghi: " << room.amenities() << "\n";
        int guests = Console::readInt("Số khách ở phòng này: ", 1, room.capacity());
        if (!Console::confirm("Đặt phòng " + std::to_string(room.number()) + " (" + room.calculateCharge(nights).str() + " cho " + std::to_string(nights) + " đêm)")) return;
        int id = hotel_.book(customerId_, room.number(), sc.checkIn, sc.checkOut, guests);
        std::cout << "  => Đặt phòng thành công! Mã đặt phòng: #" << id << ". Hủy trước ngày nhận phòng: hoàn 70% tiền đã thu.\n";
    }
    void history() const {
        Console::title("LỊCH SỬ ĐẶT PHÒNG");
        auto all = hotel_.bookingsOf(customerId_);
        if (all.empty()) std::cout << "  (Chưa có đặt phòng nào)\n";
        for (const Booking* b : all) Console::printBooking(hotel_, *b);
    }
    void doCheckIn() {
        Console::title("NHẬN PHÒNG (CHECK-IN)");
        int id = pickBooking(myBookings(BookingStatus::Confirmed), "Nhập mã đặt phòng để nhận phòng");
        if (!id) return;
        hotel_.checkIn(id);
        const Booking* b = hotel_.findBooking(id);
        std::cout << "  => Check-in thành công lúc " << b->actualIn().toString() << ". Chúc quý khách lưu trú vui vẻ tại phòng " << b->roomNumber() << "!\n";
    }
    void orderService() {
        Console::title("GỌI DỊCH VỤ");
        int id = pickBooking(myBookings(BookingStatus::CheckedIn), "Chọn đặt phòng đang lưu trú");
        if (!id) return;
        for (const auto& s : hotel_.services())
            std::cout << "  " << s->id() << ". " << util::padRight(s->name(), 18) << s->price() << " / " << s->unit() << "\n";
        int sid = Console::readInt("Chọn dịch vụ (0 = quay lại): ", 0, static_cast<int>(hotel_.services().size()));
        if (!sid) return;
        int qty = Console::readInt("Số lượng: ", 1, 50);
        hotel_.addService(id, sid, qty);
        std::cout << "  => Đã thêm dịch vụ vào hóa đơn phòng.\n";
    }
    void doCheckOut() {
        Console::title("TRẢ PHÒNG & THANH TOÁN (CHECK-OUT)");
        int id = pickBooking(myBookings(BookingStatus::CheckedIn), "Chọn đặt phòng cần trả");
        if (!id) return;
        const auto& pays = hotel_.payments();
        for (size_t i = 0; i < pays.size(); ++i)
            std::cout << "  " << i + 1 << ". " << pays[i]->name() << " (phụ phí " << static_cast<int>(std::lround(pays[i]->feeRate() * 100)) << "%)\n";
        int p = Console::readInt("Phương thức thanh toán: ", 1, static_cast<int>(pays.size()));
        std::cout << hotel_.previewInvoice(id, static_cast<size_t>(p - 1));
        if (!Console::confirm("Xác nhận thanh toán và trả phòng")) return;
        hotel_.checkOut(id, static_cast<size_t>(p - 1));
        const Booking* b = hotel_.findBooking(id);
        std::cout << "  => Trả phòng lúc " << b->actualOut().toString() << ". Cảm ơn quý khách! Hãy đánh giá dịch vụ ở mục 7.\n";
    }
    void doCancel() {
        Console::title("HỦY ĐẶT PHÒNG");
        int id = pickBooking(myBookings(BookingStatus::Confirmed), "Nhập mã đặt phòng muốn hủy");
        if (!id) return;
        if (!Console::confirm("Chắc chắn hủy đặt phòng #" + std::to_string(id))) return;
        hotel_.cancel(id);
        std::cout << "  => Đã hủy đặt phòng.\n";
    }
    void doReview() {
        Console::title("ĐÁNH GIÁ DỊCH VỤ");
        auto list = myBookings(BookingStatus::CheckedOut);
        list.erase(std::remove_if(list.begin(), list.end(), [this](const Booking* b) { return hotel_.hasReview(b->id()); }), list.end());
        int id = pickBooking(list, "Chọn đặt phòng muốn đánh giá");
        if (!id) return;
        int c = Console::readInt("Độ sạch sẽ (1-5): ", 1, 5);
        int s = Console::readInt("Thái độ phục vụ (1-5): ", 1, 5);
        int f = Console::readInt("Tiện nghi phòng (1-5): ", 1, 5);
        std::string cm = Console::readLine("Nhận xét (có thể bỏ trống): ");
        hotel_.addReview(id, c, s, f, cm);
        std::cout << "  => Cảm ơn quý khách đã đánh giá!\n";
    }
    void profile() {
        Console::title("THÔNG TIN CÁ NHÂN");
        std::cout << *hotel_.findCustomer(customerId_) << "\n";
        if (!Console::confirm("Cập nhật họ tên / email")) return;
        std::string name = Console::readLine("Họ tên mới: ");
        std::string email = Console::readLine("Email mới: ");
        hotel_.updateCustomer(customerId_, name, email);
        std::cout << "  => Đã cập nhật.\n";
    }

public:
    CustomerPortal(Hotel& hotel, int customerId) : hotel_(hotel), customerId_(customerId) {}

    void run() {
        while (true) {
            const Customer* c = hotel_.findCustomer(customerId_);
            Console::title("XIN CHÀO " + c->name() + " - Hạng " + c->tier() + " (" + std::to_string(c->points()) + " điểm) - Ngày " + hotel_.today().toString());
            std::cout << "1. Tìm & đặt phòng\n2. Xem sơ đồ khách sạn\n3. Lịch sử đặt phòng\n4. Nhận phòng (check-in)\n"
                         "5. Gọi dịch vụ\n6. Trả phòng & thanh toán (check-out)\n7. Đánh giá dịch vụ\n8. Hủy đặt phòng\n"
                         "9. Thông tin cá nhân\n0. Đăng xuất\n";
            int ch = Console::readInt("Chọn: ", 0, 9);
            if (ch == 0) return;
            try {
                switch (ch) {
                    case 1: searchAndBook(); break;
                    case 2: HotelMap(hotel_).print(std::cout, Console::readDate("Xem sơ đồ ngày (dd/mm/yyyy): ")); break;
                    case 3: history(); break;
                    case 4: doCheckIn(); break;
                    case 5: orderService(); break;
                    case 6: doCheckOut(); break;
                    case 7: doReview(); break;
                    case 8: doCancel(); break;
                    case 9: profile(); break;
                }
            } catch (const HotelException& e) {
                std::cout << "  ! " << e.what() << "\n";
            }
        }
    }
};

// ===== AdminPortal: quản lý doanh thu, khách hàng, đặt phòng, tình trạng phòng, đánh giá =====
class AdminPortal {
private:
    Hotel& hotel_;

    void roomList() const {
        Console::title("TÌNH TRẠNG PHÒNG NGÀY " + hotel_.today().toString());
        for (const auto& r : hotel_.rooms()) {
            RoomStatus st = hotel_.statusOn(*r, hotel_.today());
            std::string name = st == RoomStatus::Available ? "Trống" : st == RoomStatus::Reserved ? "Đã đặt" : st == RoomStatus::Occupied ? "Đang ở" : "Bảo trì";
            std::cout << "  " << util::padRight(std::to_string(r->number()), 6) << util::padRight(r->tierName(), 10) << util::padRight(r->bedName(), 12)
                      << util::padRight(r->basePrice().str(), 16) << name << "\n";
        }
    }
    void customerList() const {
        Console::title("DANH SÁCH KHÁCH HÀNG");
        if (hotel_.customers().empty()) std::cout << "  (Chưa có khách hàng)\n";
        for (const auto& kv : hotel_.customers()) std::cout << "  " << kv.second << "\n";  // << đa hình qua Person::display
    }
    void bookingList() const {
        Console::title("TẤT CẢ ĐẶT PHÒNG");
        if (hotel_.bookings().empty()) std::cout << "  (Chưa có đặt phòng)\n";
        for (const auto& b : hotel_.bookings()) {
            auto it = hotel_.customers().find(b.customerId());
            std::cout << " KH: " << util::padRight(it == hotel_.customers().end() ? "?" : it->second.name(), 20);
            Console::printBooking(hotel_, b);
        }
    }
    void revenueReport() const {
        Console::title("BÁO CÁO DOANH THU");
        std::cout << "Tổng doanh thu: " << hotel_.totalRevenue() << "\nTheo tháng:\n";
        for (const auto& kv : hotel_.revenueByMonth()) std::cout << "  " << kv.first << ": " << kv.second << "\n";
        std::cout << "Theo hạng phòng:\n";
        for (const auto& kv : hotel_.revenueByTier()) std::cout << "  " << kv.first << ": " << kv.second << "\n";
        std::cout << "Công suất phòng hôm nay: " << Console::fmt1(hotel_.occupancyRate(hotel_.today())) << "%\n";
        std::cout << "Điểm đánh giá trung bình: " << (hotel_.reviews().empty() ? std::string("chưa có") : Console::fmt1(hotel_.averageRating()) + "/5") << "\n";
        if (Console::confirm("Xem doanh thu theo khoảng ngày")) {
            Date from = Console::readDate("Từ ngày: ");
            Date to = Console::readDate("Đến ngày: ");
            std::cout << "Doanh thu " << from << " - " << to << ": " << hotel_.revenueBetween(from, to) << "\n";
        }
    }
    void reviewList() const {
        Console::title("ĐÁNH GIÁ CỦA KHÁCH (điểm cao -> thấp)");
        auto sorted = hotel_.reviews();
        std::sort(sorted.begin(), sorted.end(), [](const Review& a, const Review& b) { return b < a; });  // dùng Review::operator<
        if (sorted.empty()) std::cout << "  (Chưa có đánh giá)\n";
        for (const auto& r : sorted) {
            const Booking* b = hotel_.findBooking(r.bookingId());
            std::cout << "  " << Console::fmt1(r.average()) << "/5 | Phòng " << (b ? std::to_string(b->roomNumber()) : "?")
                      << " | Sạch " << r.cleanliness() << ", Phục vụ " << r.service() << ", Tiện nghi " << r.facilities() << " | " << r.comment() << "\n";
        }
    }
    void manageRoom() {
        int number = Console::readInt("Số phòng: ", 1, 99999);
        const Room* r = hotel_.findRoom(number);
        if (!r) throw HotelException("Không có phòng này.");
        bool maint = r->isUnderMaintenance();
        std::cout << "1. " << (maint ? "Kết thúc bảo trì" : "Chuyển sang bảo trì") << "\n2. Đổi giá/đêm (hiện " << r->basePrice() << ")\n0. Quay lại\n";
        int ch = Console::readInt("Chọn: ", 0, 2);
        if (ch == 1) { hotel_.setMaintenance(number, !maint); std::cout << "  => Đã cập nhật tình trạng phòng.\n"; }
        if (ch == 2) { hotel_.setRoomPrice(number, Money(Console::readInt("Giá mới (VND): ", 1, 100000000))); std::cout << "  => Đã đổi giá.\n"; }
    }

public:
    explicit AdminPortal(Hotel& hotel) : hotel_(hotel) {}
    void run() {
        while (true) {
            Console::title("QUẢN LÝ KHÁCH SẠN - Ngày " + hotel_.today().toString());
            std::cout << "1. Sơ đồ khách sạn\n2. Tình trạng phòng\n3. Khách hàng\n4. Đặt phòng (check-in/out)\n"
                         "5. Báo cáo doanh thu\n6. Đánh giá của khách\n7. Bảo trì phòng / đổi giá\n0. Đăng xuất\n";
            int ch = Console::readInt("Chọn: ", 0, 7);
            if (ch == 0) return;
            try {
                switch (ch) {
                    case 1: HotelMap(hotel_).print(std::cout, Console::readDate("Xem sơ đồ ngày (dd/mm/yyyy): ")); break;
                    case 2: roomList(); break;
                    case 3: customerList(); break;
                    case 4: bookingList(); break;
                    case 5: revenueReport(); break;
                    case 6: reviewList(); break;
                    case 7: manageRoom(); break;
                }
            } catch (const HotelException& e) {
                std::cout << "  ! " << e.what() << "\n";
            }
        }
    }
};

// ===== Application: menu chính =====
class Application {
private:
    Hotel hotel_;

    void registerAndLogin() {
        Console::title("ĐĂNG KÝ KHÁCH HÀNG");
        std::string name = Console::readLine("Họ tên: ");
        std::string phone = Console::readLine("Số điện thoại: ");
        std::string email = Console::readLine("Email: ");
        std::string card = Console::readLine("CCCD/CMND: ");
        int id = hotel_.registerCustomer(name, phone, email, card);
        std::cout << "  => Đăng ký thành công! Mã khách hàng: KH" << id << "\n";
        CustomerPortal(hotel_, id).run();
    }
    void login() {
        std::string phone = Console::readLine("Số điện thoại đã đăng ký: ");
        Customer* c = hotel_.findCustomerByPhone(phone);
        if (!c) throw HotelException("Chưa có tài khoản với số điện thoại này. Hãy chọn mục Đăng ký.");
        CustomerPortal(hotel_, c->id()).run();
    }
    void adminLogin() {
        if (!hotel_.adminLogin(Console::readLine("Mật khẩu quản lý: "))) throw HotelException("Sai mật khẩu.");
        AdminPortal(hotel_).run();
    }

public:
    Application() : hotel_("SUNRISE HOTEL") {}
    void run() {
        if (hotel_.skippedLines() > 0)
            std::cout << "Cảnh báo: bỏ qua " << hotel_.skippedLines() << " dòng dữ liệu lỗi khi đọc file.\n";
        while (true) {
            Console::title(hotel_.name() + " - Ngày hệ thống " + hotel_.today().toString());
            std::cout << "1. Đăng nhập khách hàng (bằng số điện thoại)\n2. Đăng ký khách hàng mới\n3. Xem sơ đồ khách sạn\n"
                         "4. Quản lý (mật khẩu mặc định: admin123)\n5. Đổi ngày hệ thống (chế độ demo)\n0. Thoát\n";
            int ch = Console::readInt("Chọn: ", 0, 5);
            if (ch == 0) return;
            try {
                switch (ch) {
                    case 1: login(); break;
                    case 2: registerAndLogin(); break;
                    case 3: HotelMap(hotel_).print(std::cout, hotel_.today()); break;
                    case 4: adminLogin(); break;
                    case 5: hotel_.setToday(Console::readDate("Ngày hệ thống mới (dd/mm/yyyy): ")); break;
                }
            } catch (const HotelException& e) {
                std::cout << "  ! " << e.what() << "\n";
            }
        }
    }
};

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);  // hiển thị tiếng Việt có dấu trên Windows
    SetConsoleCP(CP_UTF8);
#endif
    try {
        Application app;
        app.run();
        std::cout << "Hẹn gặp lại!\n";
    } catch (const EndOfInput&) {
        std::cout << "\nHẹn gặp lại!\n";
    } catch (const std::exception& e) {
        std::cerr << "Lỗi nghiêm trọng: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
