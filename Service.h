// Service.h - Dịch vụ đi kèm (Service) và phương thức thanh toán (Payment)
#pragma once
#include "Common.h"

// ===== Service: LỚP TRỪU TƯỢNG #3 - dịch vụ khách gọi trong thời gian lưu trú =====
class Service {
private:
    int id_;
    std::string name_;
    Money price_;

public:
    Service(int id, const std::string& name, const Money& price) : id_(id), name_(name), price_(price) {}
    virtual ~Service() = default;
    int id() const { return id_; }
    const std::string& name() const { return name_; }
    const Money& price() const { return price_; }

    virtual Money cost(int quantity) const = 0;  // mỗi loại dịch vụ tính tiền khác nhau
    virtual std::string unit() const = 0;
};

// Dịch vụ tính một lần cho mỗi yêu cầu (đưa đón sân bay, trả phòng muộn...)
class FixedPriceService : public Service {
public:
    using Service::Service;
    Money cost(int) const override { return price(); }
    std::string unit() const override { return "lần"; }
};

// Dịch vụ tính theo số lượng (bữa sáng, giặt ủi, spa...)
class PerUnitService : public Service {
private:
    std::string unit_;

public:
    PerUnitService(int id, const std::string& name, const Money& price, const std::string& unit)
        : Service(id, name, price), unit_(unit) {}
    Money cost(int quantity) const override { return price() * quantity; }
    std::string unit() const override { return unit_; }
};

// ===== Payment: LỚP TRỪU TƯỢNG #4 - phương thức thanh toán, mỗi loại có phụ phí riêng =====
class Payment {
public:
    virtual ~Payment() = default;
    virtual std::string name() const = 0;
    virtual double feeRate() const = 0;
    virtual Money fee(const Money& amount) const { return amount * feeRate(); }
};

class CashPayment : public Payment {
public:
    std::string name() const override { return "Tiền mặt"; }
    double feeRate() const override { return 0.0; }
};

class CardPayment : public Payment {
public:
    std::string name() const override { return "Thẻ ngân hàng"; }
    double feeRate() const override { return 0.02; }
};

class EWalletPayment : public Payment {
public:
    std::string name() const override { return "Ví điện tử"; }
    double feeRate() const override { return 0.01; }
};
