// Booking.h - Đặt phòng (Booking), Hóa đơn (Invoice), Đánh giá (Review), và lớp đọc/ghi file (DataStore)
#pragma once
#include <fstream>
#include "Common.h"

enum class BookingStatus { Confirmed, CheckedIn, CheckedOut, Cancelled };

struct ServiceUsage {
    int serviceId;
    int quantity;
};

// ===== Booking: một lượt đặt phòng, quản lý vòng đời Confirmed -> CheckedIn -> CheckedOut =====
// Quan hệ: Booking "có" các ServiceUsage (hợp thành - composition, xóa Booking thì mất luôn),
//          Booking "tham chiếu" Customer và Room qua mã (liên kết - association).
class Booking : public ISerializable {
private:
    int id_;
    int customerId_;
    int roomNumber_;
    Date checkIn_;
    Date checkOut_;
    int guests_;
    BookingStatus status_;
    DateTime actualIn_;
    DateTime actualOut_;
    std::vector<ServiceUsage> usages_;
    std::string paymentMethod_;
    Money totalPaid_;   // tiền đã thu TRƯỚC khi đặt / ở luôn
    Date payDate_;      // ngày thu tiền
    Money extra_;       // dịch vụ phát sinh thu khi trả phòng
    Money refund_;      // tiền hoàn khi hủy
    Date refundDate_;

public:
    Booking(int id, int customerId, int roomNumber, const Date& in, const Date& out, int guests)
        : id_(id), customerId_(customerId), roomNumber_(roomNumber), checkIn_(in), checkOut_(out),
          guests_(guests), status_(BookingStatus::Confirmed), paymentMethod_("-") {
        if (!(in < out)) throw HotelException("Ngày trả phòng phải sau ngày nhận phòng.");
        if (guests < 1) throw HotelException("Số khách phải từ 1 trở lên.");
    }

    int id() const { return id_; }
    int customerId() const { return customerId_; }
    int roomNumber() const { return roomNumber_; }
    const Date& checkIn() const { return checkIn_; }
    const Date& checkOut() const { return checkOut_; }
    int guests() const { return guests_; }
    BookingStatus status() const { return status_; }
    const DateTime& actualIn() const { return actualIn_; }
    const DateTime& actualOut() const { return actualOut_; }
    const std::vector<ServiceUsage>& usages() const { return usages_; }
    const std::string& paymentMethod() const { return paymentMethod_; }
    const Money& totalPaid() const { return totalPaid_; }
    const Date& payDate() const { return payDate_; }
    const Money& extra() const { return extra_; }
    const Money& refund() const { return refund_; }
    const Date& refundDate() const { return refundDate_; }
    void recordPayment(const Money& amount, const std::string& method, const Date& d) { totalPaid_ = amount; paymentMethod_ = method; payDate_ = d; }

    int nights() const { return checkOut_ - checkIn_; }
    bool isActive() const { return status_ == BookingStatus::Confirmed || status_ == BookingStatus::CheckedIn; }
    // Hai khoảng [in,out) giao nhau khi và chỉ khi checkIn_ < out && in < checkOut_
    bool overlaps(const Date& in, const Date& out) const { return checkIn_ < out && in < checkOut_; }
    bool covers(const Date& d) const { return !(d < checkIn_) && d < checkOut_; }

    // ---- Chuyển trạng thái: chỉ Booking mới được tự đổi trạng thái của chính nó ----
    void markCheckedIn(const DateTime& t) {
        if (status_ != BookingStatus::Confirmed) throw HotelException("Đặt phòng không ở trạng thái chờ nhận phòng.");
        status_ = BookingStatus::CheckedIn;
        actualIn_ = t;
    }
    void markCheckedOut(const DateTime& t, const Money& extra) {  // tiền phòng đã thu trước, chỉ thu thêm dịch vụ phát sinh
        if (status_ != BookingStatus::CheckedIn) throw HotelException("Khách chưa nhận phòng nên không thể trả phòng.");
        status_ = BookingStatus::CheckedOut;
        actualOut_ = t;
        extra_ = extra;
    }
    Money cancel(const Date& today) {  // hủy trước ngày nhận phòng: giữ lại 30% tiền đã thu, hoàn 70%
        if (status_ != BookingStatus::Confirmed) throw HotelException("Chỉ hủy được đặt phòng chưa nhận phòng.");
        status_ = BookingStatus::Cancelled;
        refund_ = totalPaid_ * 0.7;
        refundDate_ = today;
        return refund_;
    }
    void addService(int serviceId, int qty) {
        for (auto& u : usages_)
            if (u.serviceId == serviceId) { u.quantity += qty; return; }
        usages_.push_back(ServiceUsage{serviceId, qty});
    }

    static std::string statusName(BookingStatus s) {
        switch (s) {
            case BookingStatus::Confirmed: return "Đã xác nhận";
            case BookingStatus::CheckedIn: return "Đang lưu trú";
            case BookingStatus::CheckedOut: return "Đã trả phòng";
            case BookingStatus::Cancelled: return "Đã hủy";
        }
        return "?";
    }

    bool operator==(const Booking& o) const { return id_ == o.id_; }

    std::string serialize() const override {
        std::string us;
        for (size_t i = 0; i < usages_.size(); ++i) {
            if (i) us += ";";
            us += std::to_string(usages_[i].serviceId) + ":" + std::to_string(usages_[i].quantity);
        }
        return std::to_string(id_) + "|" + std::to_string(customerId_) + "|" + std::to_string(roomNumber_) + "|" +
               checkIn_.toString() + "|" + checkOut_.toString() + "|" + std::to_string(guests_) + "|" +
               std::to_string(static_cast<int>(status_)) + "|" + actualIn_.toString() + "|" + actualOut_.toString() + "|" +
               paymentMethod_ + "|" + std::to_string(totalPaid_.amount()) + "|" + us + "|" + payDate_.toString() + "|" + std::to_string(extra_.amount()) + "|" + std::to_string(refund_.amount()) + "|" + refundDate_.toString();
    }
    static Booking fromLine(const std::string& line) {
        auto f = util::split(line, '|');
        if (f.size() != 12 && f.size() != 16) throw HotelException("Dòng đặt phòng không hợp lệ.");
        Date in, out;
        if (!Date::parse(f[3], in) || !Date::parse(f[4], out)) throw HotelException("Ngày trong file không hợp lệ.");
        Booking b(std::stoi(f[0]), std::stoi(f[1]), std::stoi(f[2]), in, out, std::stoi(f[5]));
        int st = std::stoi(f[6]);
        if (st < 0 || st > 3) throw HotelException("Trạng thái không hợp lệ.");
        b.status_ = static_cast<BookingStatus>(st);
        b.actualIn_ = DateTime::fromString(f[7]);
        b.actualOut_ = DateTime::fromString(f[8]);
        b.paymentMethod_ = f[9];
        b.totalPaid_ = Money(std::stoll(f[10]));
        if (!f[11].empty()) {
            for (const auto& tok : util::split(f[11], ';')) {
                auto kv = util::split(tok, ':');
                if (kv.size() != 2) throw HotelException("Dịch vụ trong file không hợp lệ.");
                b.usages_.push_back(ServiceUsage{std::stoi(kv[0]), std::stoi(kv[1])});
            }
        }
        if (f.size() == 16) {
            Date d;
            if (Date::parse(f[12], d)) b.payDate_ = d;
            b.extra_ = Money(std::stoll(f[13]));
            b.refund_ = Money(std::stoll(f[14]));
            if (Date::parse(f[15], d)) b.refundDate_ = d;
        } else if (b.status_ == BookingStatus::CheckedOut) b.payDate_ = b.actualOut_.date();  // dữ liệu định dạng cũ
        return b;
    }
};

// ===== Invoice: hóa đơn gồm nhiều dòng; quá tải += để thêm dòng, << để in =====
struct InvoiceLine {
    std::string description;
    Money amount;
};

class Invoice {
private:
    int bookingId_;
    std::string customerName_;
    std::vector<InvoiceLine> lines_;

public:
    Invoice(int bookingId, const std::string& customerName) : bookingId_(bookingId), customerName_(customerName) {}
    Invoice& operator+=(const InvoiceLine& line) { lines_.push_back(line); return *this; }
    Money total() const {
        Money t;
        for (const auto& l : lines_) t += l.amount;
        return t;
    }
    friend std::ostream& operator<<(std::ostream& os, const Invoice& inv) {
        const std::string bar(72, '-');
        os << bar << "\nHÓA ĐƠN - Đặt phòng #" << inv.bookingId_ << " - Khách: " << inv.customerName_ << "\n" << bar << "\n";
        for (const auto& l : inv.lines_) os << util::padRight(l.description, 52) << util::padLeft(l.amount.str(), 20) << "\n";
        os << bar << "\n" << util::padRight("TỔNG CỘNG", 52) << util::padLeft(inv.total().str(), 20) << "\n" << bar << "\n";
        return os;
    }
};

// ===== Review: đánh giá dịch vụ sau khi trả phòng (3 tiêu chí, thang 1-5) =====
class Review : public ISerializable {
private:
    int bookingId_;
    int customerId_;
    int cleanliness_;
    int service_;
    int facilities_;
    std::string comment_;

    static int checkScore(int v) {
        if (v < 1 || v > 5) throw HotelException("Điểm đánh giá phải từ 1 đến 5.");
        return v;
    }

public:
    Review(int bookingId, int customerId, int cleanliness, int service, int facilities, const std::string& comment)
        : bookingId_(bookingId), customerId_(customerId), cleanliness_(checkScore(cleanliness)),
          service_(checkScore(service)), facilities_(checkScore(facilities)), comment_(util::trim(util::sanitize(comment))) {}

    int bookingId() const { return bookingId_; }
    int customerId() const { return customerId_; }
    int cleanliness() const { return cleanliness_; }
    int service() const { return service_; }
    int facilities() const { return facilities_; }
    const std::string& comment() const { return comment_; }
    double average() const { return (cleanliness_ + service_ + facilities_) / 3.0; }

    bool operator<(const Review& o) const { return average() < o.average(); }  // dùng để sắp xếp

    std::string serialize() const override {
        return std::to_string(bookingId_) + "|" + std::to_string(customerId_) + "|" + std::to_string(cleanliness_) + "|" +
               std::to_string(service_) + "|" + std::to_string(facilities_) + "|" + comment_;
    }
    static Review fromLine(const std::string& line) {
        auto f = util::split(line, '|');
        if (f.size() != 6) throw HotelException("Dòng đánh giá không hợp lệ.");
        return Review(std::stoi(f[0]), std::stoi(f[1]), std::stoi(f[2]), std::stoi(f[3]), std::stoi(f[4]), f[5]);
    }
};

// ===== DataStore: tầng đọc/ghi file văn bản (mỗi dòng một đối tượng) =====
class DataStore {
private:
    std::string prefix_;

public:
    explicit DataStore(const std::string& prefix = "") : prefix_(prefix) {}

    std::vector<std::string> readLines(const std::string& file) const {
        std::vector<std::string> lines;
        std::ifstream in(prefix_ + file);
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty()) lines.push_back(line);
        }
        return lines;  // file chưa tồn tại (lần chạy đầu) -> danh sách rỗng
    }
    void writeLines(const std::string& file, const std::vector<std::string>& lines) const {
        std::ofstream out(prefix_ + file, std::ios::trunc);
        if (!out) throw HotelException("Không thể ghi file " + prefix_ + file);
        for (const auto& l : lines) out << l << '\n';
    }
};
