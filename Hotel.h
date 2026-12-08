// Hotel.h - Lớp trung tâm: sở hữu phòng, khách, đặt phòng, đánh giá và chứa toàn bộ nghiệp vụ
#pragma once
#include <map>
#include <memory>
#include "Common.h"
#include "Person.h"
#include "Room.h"
#include "Service.h"
#include "Booking.h"

struct SearchCriteria {
    Date checkIn;
    Date checkOut;
    int guests = 1;
    int tier = 0;  // 0: tất cả, 1: Standard, 2: VIP
    int bed = 0;   // 0: tất cả, 1: giường đơn, 2: giường đôi
};

// Quan hệ: Hotel HỢP THÀNH (composition) với Room/Service/Payment (unique_ptr - Hotel hủy thì chúng mất),
//          Hotel KẾT HỢP (aggregation) Customer/Booking/Review qua các container STL.
class Hotel {
private:
    std::string name_;
    Date today_;  // "ngày hệ thống", mặc định là hôm nay, có thể chỉnh để demo
    DataStore store_;
    Staff manager_;
    std::vector<std::unique_ptr<Room>> rooms_;          // STL vector + con trỏ thông minh -> đa hình
    std::map<int, Customer> customers_;                 // STL map: tra cứu theo mã khách
    std::vector<Booking> bookings_;
    std::vector<Review> reviews_;
    std::vector<std::unique_ptr<Service>> services_;    // đa hình: FixedPriceService / PerUnitService
    std::vector<std::unique_ptr<Payment>> payments_;    // đa hình: Cash / Card / EWallet
    int nextCustomerId_ = 1;
    int nextBookingId_ = 1;
    int skippedLines_ = 0;

    // ---------- tra cứu nội bộ (ném HotelException nếu không thấy) ----------
    const Room& roomRef(int number) const {
        for (const auto& r : rooms_) if (r->number() == number) return *r;
        throw HotelException("Không có phòng số " + std::to_string(number) + ".");
    }
    Room& roomRef(int number) { return const_cast<Room&>(static_cast<const Hotel*>(this)->roomRef(number)); }
    Booking& bookingRef(int id) {
        auto it = std::find_if(bookings_.begin(), bookings_.end(), [id](const Booking& b) { return b.id() == id; });
        if (it == bookings_.end()) throw HotelException("Không tìm thấy mã đặt phòng #" + std::to_string(id) + ".");
        return *it;
    }
    Customer& customerRef(int id) {
        auto it = customers_.find(id);
        if (it == customers_.end()) throw HotelException("Không tìm thấy khách hàng.");
        return it->second;
    }
    const Service& serviceRef(int id) const {
        for (const auto& s : services_) if (s->id() == id) return *s;
        throw HotelException("Không có dịch vụ mã " + std::to_string(id) + ".");
    }

    // ---------- đọc / ghi file ----------
    void buildDefaultRooms() {  // 5 tầng x 6 phòng: tầng 1-3 Standard, tầng 4-5 VIP; 3 phòng đơn + 3 phòng đôi mỗi tầng
        for (int floor = 1; floor <= 5; ++floor)
            for (int i = 1; i <= 6; ++i) {
                std::string tier = floor >= 4 ? "VIP" : "STD";
                BedType bed = i <= 3 ? BedType::Single : BedType::Double;
                rooms_.push_back(RoomFactory::create(tier, floor * 100 + i, floor, bed, RoomFactory::defaultPrice(tier, bed)));
            }
    }
    void load() {
        for (const auto& line : store_.readLines("rooms.txt")) {
            try { rooms_.push_back(RoomFactory::fromLine(line)); } catch (const std::exception&) { ++skippedLines_; }
        }
        if (rooms_.empty()) buildDefaultRooms();
        std::sort(rooms_.begin(), rooms_.end(), [](const std::unique_ptr<Room>& a, const std::unique_ptr<Room>& b) { return *a < *b; });

        for (const auto& line : store_.readLines("customers.txt")) {
            try {
                Customer c = Customer::fromLine(line);
                nextCustomerId_ = std::max(nextCustomerId_, c.id() + 1);
                customers_.emplace(c.id(), c);
            } catch (const std::exception&) { ++skippedLines_; }
        }
        for (const auto& line : store_.readLines("bookings.txt")) {
            try {
                Booking b = Booking::fromLine(line);
                nextBookingId_ = std::max(nextBookingId_, b.id() + 1);
                bookings_.push_back(b);
            } catch (const std::exception&) { ++skippedLines_; }
        }
        for (const auto& line : store_.readLines("reviews.txt")) {
            try { reviews_.push_back(Review::fromLine(line)); } catch (const std::exception&) { ++skippedLines_; }
        }
    }
    void save() const {
        std::vector<std::string> lines;
        for (const auto& r : rooms_) lines.push_back(r->serialize());
        store_.writeLines("rooms.txt", lines);
        lines.clear();
        for (const auto& kv : customers_) lines.push_back(kv.second.serialize());
        store_.writeLines("customers.txt", lines);
        lines.clear();
        for (const auto& b : bookings_) lines.push_back(b.serialize());
        store_.writeLines("bookings.txt", lines);
        lines.clear();
        for (const auto& r : reviews_) lines.push_back(r.serialize());
        store_.writeLines("reviews.txt", lines);
    }

    // ---------- tính tiền (đa hình: Room::calculateCharge, Service::cost, Payment::fee) ----------
    Invoice roomInvoice(const Customer* cus, const Room& room, int nights, const Payment& pay, int bookingId) {  // khách trả TRƯỚC
        Invoice inv(bookingId, cus ? cus->name() : "Khách mới");
        inv += InvoiceLine{"Tiền phòng " + std::to_string(room.number()) + " (" + room.tierName() + ", " + room.bedName() + ", " + std::to_string(nights) + " đêm)",
                           room.calculateCharge(nights)};
        double rate = cus ? cus->discountRate() : 0.0;
        if (rate > 0) {
            int pct = static_cast<int>(std::lround(rate * 100));
            inv += InvoiceLine{"Ưu đãi hội viên " + cus->tier() + " (-" + std::to_string(pct) + "%)", -(inv.total() * rate)};
        }
        Money fee = pay.fee(inv.total());
        if (fee.amount() > 0) inv += InvoiceLine{"Phụ phí thanh toán: " + pay.name(), fee};
        return inv;
    }
    Invoice extraInvoice(const Booking& b, const Payment& pay) {  // lúc trả phòng: chỉ dịch vụ phát sinh
        Invoice inv(b.id(), customerRef(b.customerId()).name());
        for (const auto& u : b.usages()) {
            const Service& s = serviceRef(u.serviceId);
            inv += InvoiceLine{s.name() + " x" + std::to_string(u.quantity) + " " + s.unit(), s.cost(u.quantity)};
        }
        inv += InvoiceLine{"Tiền phòng: đã thanh toán trước (" + b.paymentMethod() + ")", Money(0)};
        Money fee = pay.fee(inv.total());
        if (fee.amount() > 0) inv += InvoiceLine{"Phụ phí thanh toán: " + pay.name(), fee};
        return inv;
    }

public:
    explicit Hotel(const std::string& name)
        : name_(name), today_(Date::today()), store_(""),
          manager_(1, "Quản lý", "0900000000", "admin@hotel.vn", "Quản lý", "admin123") {
        services_.push_back(std::make_unique<PerUnitService>(1, "Bữa sáng", Money(120000), "suất"));
        services_.push_back(std::make_unique<PerUnitService>(2, "Giặt ủi", Money(50000), "kg"));
        services_.push_back(std::make_unique<PerUnitService>(3, "Spa", Money(500000), "lượt"));
        services_.push_back(std::make_unique<FixedPriceService>(4, "Đưa đón sân bay", Money(250000)));
        services_.push_back(std::make_unique<FixedPriceService>(5, "Trả phòng muộn", Money(200000)));
        payments_.push_back(std::make_unique<CashPayment>());
        payments_.push_back(std::make_unique<CardPayment>());
        payments_.push_back(std::make_unique<EWalletPayment>());
        load();
        save();  // lần chạy đầu: tạo sẵn các file dữ liệu
    }

    // ---------- thông tin chung ----------
    const std::string& name() const { return name_; }
    const Date& today() const { return today_; }
    void setToday(const Date& d) { today_ = d; }
    int skippedLines() const { return skippedLines_; }
    const std::vector<std::unique_ptr<Room>>& rooms() const { return rooms_; }
    const std::map<int, Customer>& customers() const { return customers_; }
    const std::vector<Booking>& bookings() const { return bookings_; }
    const std::vector<Review>& reviews() const { return reviews_; }
    const std::vector<std::unique_ptr<Service>>& services() const { return services_; }
    const std::vector<std::unique_ptr<Payment>>& payments() const { return payments_; }
    bool adminLogin(const std::string& pw) const { return manager_.authenticate(pw); }

    // ---------- khách hàng ----------
    int registerCustomer(const std::string& name, const std::string& phone, const std::string& email, const std::string& idCard) {
        if (findCustomerByPhone(util::trim(phone))) throw HotelException("Số điện thoại này đã được đăng ký.");
        Customer c(nextCustomerId_, name, phone, email, idCard);  // constructor tự kiểm tra dữ liệu
        customers_.emplace(c.id(), c);
        ++nextCustomerId_;
        save();
        return c.id();
    }
    Customer* findCustomer(int id) {
        auto it = customers_.find(id);
        return it == customers_.end() ? nullptr : &it->second;
    }
    Customer* findCustomerByPhone(const std::string& phone) {
        for (auto& kv : customers_) if (kv.second.phone() == phone) return &kv.second;
        return nullptr;
    }
    void updateCustomer(int id, const std::string& name, const std::string& email) {
        Customer copy = customerRef(id);  // sửa trên bản sao để lỗi giữa chừng không làm hỏng dữ liệu gốc
        copy.setName(name);
        copy.setEmail(email);
        customerRef(id) = copy;
        save();
    }

    // ---------- phòng ----------
    const Room* findRoom(int number) const {
        for (const auto& r : rooms_) if (r->number() == number) return r.get();
        return nullptr;
    }
    bool isFree(int roomNumber, const Date& in, const Date& out) const {
        for (const auto& b : bookings_)
            if (b.roomNumber() == roomNumber && b.isActive() && b.overlaps(in, out)) return false;
        return true;
    }
    // Tình trạng phòng vào một ngày bất kỳ (tính từ các đặt phòng, không lưu trùng lặp)
    RoomStatus statusOn(const Room& r, const Date& d) const {
        if (r.isUnderMaintenance()) return RoomStatus::Maintenance;
        for (const auto& b : bookings_)
            if (b.roomNumber() == r.number() && b.isActive() && b.covers(d))
                return b.status() == BookingStatus::CheckedIn ? RoomStatus::Occupied : RoomStatus::Reserved;
        return RoomStatus::Available;
    }
    // Tìm phòng trống theo điều kiện, sắp xếp theo giá tăng dần (giống bộ lọc của Booking/Agoda)
    std::vector<const Room*> search(const SearchCriteria& sc) const {
        std::vector<const Room*> result;
        for (const auto& r : rooms_) {
            if (r->isUnderMaintenance()) continue;
            if (sc.tier == 1 && r->tierCode() != "STD") continue;
            if (sc.tier == 2 && r->tierCode() != "VIP") continue;
            if (sc.bed == 1 && r->bed() != BedType::Single) continue;
            if (sc.bed == 2 && r->bed() != BedType::Double) continue;
            if (r->capacity() < sc.guests) continue;
            if (!isFree(r->number(), sc.checkIn, sc.checkOut)) continue;
            result.push_back(r.get());
        }
        std::stable_sort(result.begin(), result.end(), [](const Room* a, const Room* b) { return a->basePrice() < b->basePrice(); });
        return result;
    }
    void setMaintenance(int roomNumber, bool on) {
        Room& r = roomRef(roomNumber);
        if (on)
            for (const auto& b : bookings_)
                if (b.roomNumber() == roomNumber && b.isActive() && today_ < b.checkOut())
                    throw HotelException("Phòng đang có khách hoặc có lịch đặt, chưa thể chuyển sang bảo trì.");
        r.setMaintenance(on);
        save();
    }
    void setRoomPrice(int roomNumber, const Money& price) {
        roomRef(roomNumber).setBasePrice(price);
        save();
    }

    // ---------- đặt phòng / nhận phòng / dịch vụ / trả phòng / hủy ----------
    const Booking* findBooking(int id) const {
        for (const auto& b : bookings_) if (b.id() == id) return &b;
        return nullptr;
    }
    std::vector<const Booking*> bookingsOf(int customerId) const {
        std::vector<const Booking*> out;
        for (const auto& b : bookings_) if (b.customerId() == customerId) out.push_back(&b);
        return out;
    }
    int book(int customerId, int roomNumber, const Date& in, const Date& out, int guests, size_t payIdx = 0) {
        customerRef(customerId);
        const Room& room = roomRef(roomNumber);
        if (in < today_) throw HotelException("Ngày nhận phòng không được ở trong quá khứ.");
        if (!(in < out)) throw HotelException("Ngày trả phòng phải sau ngày nhận phòng.");
        if (out - in > 30) throw HotelException("Chỉ nhận đặt tối đa 30 đêm mỗi lần.");
        if (room.isUnderMaintenance()) throw HotelException("Phòng đang bảo trì.");
        if (guests < 1 || guests > room.capacity())
            throw HotelException("Phòng này chứa tối đa " + std::to_string(room.capacity()) + " khách.");
        if (!isFree(roomNumber, in, out)) throw HotelException("Phòng đã có người đặt trong khoảng thời gian này.");
        if (payIdx >= payments_.size()) throw HotelException("Phương thức thanh toán không hợp lệ.");
        int id = nextBookingId_;
        Invoice inv = roomInvoice(&customerRef(customerId), room, out - in, *payments_[payIdx], id);
        bookings_.emplace_back(id, customerId, roomNumber, in, out, guests);
        bookings_.back().recordPayment(inv.total(), payments_[payIdx]->name(), today_);  // thu tiền ngay khi đặt / ở luôn
        ++nextBookingId_;
        save();
        return id;
    }
    void checkIn(int bookingId) {
        Booking& b = bookingRef(bookingId);
        if (b.status() != BookingStatus::Confirmed) throw HotelException("Đặt phòng này không ở trạng thái chờ nhận phòng.");
        if (today_ < b.checkIn()) throw HotelException("Chưa đến ngày nhận phòng (" + b.checkIn().toString() + ").");
        if (!(today_ < b.checkOut())) throw HotelException("Đã quá hạn nhận phòng.");
        if (roomRef(b.roomNumber()).isUnderMaintenance()) throw HotelException("Phòng đang bảo trì.");
        for (const auto& o : bookings_)
            if (o.roomNumber() == b.roomNumber() && o.status() == BookingStatus::CheckedIn)
                throw HotelException("Phòng chưa được khách trước trả, vui lòng liên hệ lễ tân.");
        b.markCheckedIn(DateTime::at(today_));
        save();
    }
    void addService(int bookingId, int serviceId, int quantity) {
        Booking& b = bookingRef(bookingId);
        if (b.status() != BookingStatus::CheckedIn) throw HotelException("Chỉ gọi dịch vụ khi đang lưu trú.");
        serviceRef(serviceId);
        if (quantity < 1 || quantity > 50) throw HotelException("Số lượng phải từ 1 đến 50.");
        b.addService(serviceId, quantity);
        save();
    }
    Invoice quote(const Customer* cus, int roomNumber, const Date& in, const Date& out, size_t payIdx) {  // báo giá trước khi thu tiền
        if (!(in < out)) throw HotelException("Ngày trả phòng phải sau ngày nhận phòng.");
        if (payIdx >= payments_.size()) throw HotelException("Phương thức thanh toán không hợp lệ.");
        return roomInvoice(cus, roomRef(roomNumber), out - in, *payments_[payIdx], 0);
    }
    Invoice previewInvoice(int bookingId, size_t paymentIndex) {
        Booking& b = bookingRef(bookingId);
        if (b.status() != BookingStatus::CheckedIn) throw HotelException("Chỉ lập hóa đơn cho khách đang lưu trú.");
        if (paymentIndex >= payments_.size()) throw HotelException("Phương thức thanh toán không hợp lệ.");
        return extraInvoice(b, *payments_[paymentIndex]);
    }
    Invoice checkOut(int bookingId, size_t paymentIndex) {
        Booking& b = bookingRef(bookingId);
        Invoice inv = previewInvoice(bookingId, paymentIndex);
        b.markCheckedOut(DateTime::at(today_), inv.total());
        customerRef(b.customerId()).addPoints(static_cast<int>((b.totalPaid().amount() + inv.total().amount()) / 10000));  // 10.000đ = 1 điểm
        save();
        return inv;
    }
    Money cancel(int bookingId) {  // trả về số tiền hoàn lại (70% tiền đã thu)
        Booking& b = bookingRef(bookingId);
        if (b.status() != BookingStatus::Confirmed) throw HotelException("Chỉ hủy được đặt phòng chưa nhận phòng.");
        if (!(today_ < b.checkIn())) throw HotelException("Chỉ được hủy trước ngày nhận phòng.");
        Money refund = b.cancel(today_);
        save();
        return refund;
    }

    // ---------- đánh giá ----------
    bool hasReview(int bookingId) const {
        for (const auto& r : reviews_) if (r.bookingId() == bookingId) return true;
        return false;
    }
    void addReview(int bookingId, int cleanliness, int service, int facilities, const std::string& comment) {
        Booking& b = bookingRef(bookingId);
        if (b.status() != BookingStatus::CheckedOut) throw HotelException("Chỉ đánh giá được sau khi đã trả phòng.");
        if (hasReview(bookingId)) throw HotelException("Đặt phòng này đã được đánh giá.");
        reviews_.emplace_back(bookingId, b.customerId(), cleanliness, service, facilities, comment);
        save();
    }
    double averageRating() const {
        if (reviews_.empty()) return 0.0;
        double sum = 0;
        for (const auto& r : reviews_) sum += r.average();
        return sum / static_cast<double>(reviews_.size());
    }
    double roomRating(int roomNumber, int& count) const {
        double sum = 0;
        count = 0;
        for (const auto& rv : reviews_) {
            const Booking* b = findBooking(rv.bookingId());
            if (b && b->roomNumber() == roomNumber) { sum += rv.average(); ++count; }
        }
        return count > 0 ? sum / count : 0.0;
    }

    // ---------- báo cáo doanh thu (admin): tính theo NGÀY THU TIỀN ----------
    struct Txn { Date date; Money amount; std::string tier, method; };
    std::vector<Txn> transactions() const {  // thu trước (+), dịch vụ khi trả phòng (+), hoàn tiền khi hủy (-)
        std::vector<Txn> v;
        for (const auto& b : bookings_) {
            const Room* r = findRoom(b.roomNumber());
            std::string tier = r ? r->tierName() : "?";
            if (b.totalPaid().amount() > 0) v.push_back(Txn{b.payDate(), b.totalPaid(), tier, b.paymentMethod()});
            if (b.extra().amount() > 0) v.push_back(Txn{b.actualOut().date(), b.extra(), tier, b.paymentMethod()});
            if (b.refund().amount() > 0) v.push_back(Txn{b.refundDate(), -b.refund(), tier, b.paymentMethod()});
        }
        return v;
    }
    Money totalRevenue() const {
        Money t;
        for (const auto& x : transactions()) t += x.amount;
        return t;
    }
    Money revenueBetween(const Date& from, const Date& to) const {
        Money t;
        for (const auto& x : transactions()) if (!(x.date < from) && !(to < x.date)) t += x.amount;
        return t;
    }
    std::map<std::string, Money> revenueByMonth() const {
        std::map<std::string, Money> result;
        for (const auto& x : transactions()) {
            std::ostringstream key;
            key << x.date.year() << "-" << std::setfill('0') << std::setw(2) << x.date.month();
            result[key.str()] += x.amount;
        }
        return result;
    }
    std::map<std::string, Money> revenueByTier() const {
        std::map<std::string, Money> result;
        for (const auto& x : transactions()) result[x.tier] += x.amount;
        return result;
    }
    double occupancyRate(const Date& d) const {
        if (rooms_.empty()) return 0.0;
        int used = 0;
        for (const auto& r : rooms_) {
            RoomStatus s = statusOn(*r, d);
            if (s == RoomStatus::Occupied || s == RoomStatus::Reserved) ++used;
        }
        return 100.0 * used / static_cast<double>(rooms_.size());
    }
};
