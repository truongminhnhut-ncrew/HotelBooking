// web_main.cpp - Bản giao diện web: chạy file này rồi mở http://localhost:8080
// Dùng lại 100% lõi OOP (Hotel, Room, Booking...). Lớp Api chỉ chuyển yêu cầu HTTP thành lời gọi Hotel.
#if defined(_WIN32) && !defined(NOMINMAX)
#define NOMINMAX
#endif
#include <fstream>
#include <random>
#include "Hotel.h"
#include "WebServer.h"

static std::string q(const std::string& s) {  // chuỗi JSON có escape
    std::string o = "\"";
    for (char ch : s) {
        if (ch == '"' || ch == '\\') { o += '\\'; o += ch; }
        else if (static_cast<unsigned char>(ch) < 0x20) o += ' ';
        else o += ch;
    }
    return o + "\"";
}
static std::string n(long long v) { return std::to_string(v); }
static std::string arr(const std::vector<std::string>& v) {
    std::string o = "[";
    for (size_t i = 0; i < v.size(); ++i) o += (i ? "," : "") + v[i];
    return o + "]";
}

class Api {
private:
    Hotel& h_;
    std::map<std::string, std::pair<char, int>> sessions_;  // token -> (vai trò 'c' khách / 'a' quản lý, mã khách)
    std::mt19937_64 rng_;

    std::string login(char role, int cid, const std::string& name) {
        std::ostringstream t;
        t << std::hex << rng_() << rng_();
        sessions_[t.str()] = std::make_pair(role, cid);
        return "{\"token\":" + q(t.str()) + ",\"role\":" + q(std::string(1, role)) + ",\"name\":" + q(name) + "}";
    }
    int who(const HttpRequest& r, char role) {  // kiểm tra đăng nhập + đúng vai trò, trả về mã khách
        auto it = r.headers.find("x-token");
        auto s = it == r.headers.end() ? sessions_.end() : sessions_.find(it->second);
        if (s == sessions_.end() || s->second.first != role) throw HotelException("Vui lòng đăng nhập để thực hiện thao tác này.");
        return s->second.second;
    }
    void own(int cid, int id) {  // khách chỉ được thao tác trên đặt phòng của chính mình
        const Booking* b = h_.findBooking(id);
        if (!b || b->customerId() != cid) throw HotelException("Không tìm thấy đặt phòng của bạn.");
    }
    static std::string text(const Invoice& inv) { std::ostringstream o; o << inv; return "{\"invoice\":" + q(o.str()) + "}"; }

    std::string adminRoute(const HttpRequest& r) {  // thao tác của khách sạn (đã kiểm tra vai trò quản lý)
        const std::string& p = r.path;
        auto P = [&](const char* k) { return r.param(k); };
        auto I = [&](const char* k) { return std::stoi(r.param(k)); };
        auto D = [&](const char* k) { Date d; if (!Date::parse(r.param(k), d)) throw HotelException("Ngày không hợp lệ (dd/mm/yyyy)."); return d; };
        auto custOf = [&](int id) -> const Customer* { auto it = h_.customers().find(id); return it == h_.customers().end() ? nullptr : &it->second; };
        const std::string ok = "{\"ok\":true}";
        if (p == "/api/admin/rooms") {  // sơ đồ phòng + khách đang giữ phòng vào ngày chọn
            Date d = r.param("date").empty() ? h_.today() : D("date");
            std::vector<std::string> v;
            for (const auto& rm : h_.rooms()) {
                std::string bid = "0", g, in, out;
                const Booking* pick = nullptr;  // ưu tiên: đang ở (kể cả quá hạn) > đặt trùng ngày xem > lượt đặt sắp tới gần nhất
                int rank = 0;
                for (const auto& b : h_.bookings()) {
                    if (b.roomNumber() != rm->number() || !b.isActive()) continue;
                    int rk = b.status() == BookingStatus::CheckedIn ? 3 : b.covers(d) ? 2 : (d < b.checkIn() ? 1 : 0);
                    if (rk > rank || (rk == 1 && rank == 1 && b.checkIn() < pick->checkIn())) { pick = &b; rank = rk; }
                }
                int st = rm->isUnderMaintenance() ? 3 : rank == 3 ? 2 : rank >= 1 ? 1 : 0;
                if (pick && st != 3) {
                    const Customer* c = custOf(pick->customerId());
                    bid = n(pick->id()); g = c ? c->name() : "?"; in = pick->checkIn().toString(); out = pick->checkOut().toString();
                }
                v.push_back("{\"n\":" + n(rm->number()) + ",\"f\":" + n(rm->floor()) + ",\"tier\":" + q(rm->tierName()) + ",\"bed\":" + q(rm->bedName()) +
                            ",\"price\":" + n(rm->basePrice().amount()) + ",\"s\":" + n(st) + ",\"bid\":" + bid +
                            ",\"guest\":" + q(g) + ",\"in\":" + q(in) + ",\"out\":" + q(out) + "}");
            }
            return "{\"rooms\":" + arr(v) + "}";
        }
        if (p == "/api/admin/bookings") {
            std::vector<std::string> v;
            for (auto it = h_.bookings().rbegin(); it != h_.bookings().rend(); ++it) {
                const Booking& b = *it;
                const Customer* c = custOf(b.customerId());
                v.push_back("{\"id\":" + n(b.id()) + ",\"room\":" + n(b.roomNumber()) + ",\"guest\":" + q(c ? c->name() : "?") + ",\"phone\":" + q(c ? c->phone() : "") +
                            ",\"in\":" + q(b.checkIn().toString()) + ",\"out\":" + q(b.checkOut().toString()) + ",\"status\":" + n(static_cast<int>(b.status())) +
                            ",\"statusName\":" + q(Booking::statusName(b.status())) + ",\"aIn\":" + q(b.actualIn().toString()) + ",\"aOut\":" + q(b.actualOut().toString()) +
                            ",\"paid\":" + n(b.totalPaid().amount()) + ",\"extra\":" + n(b.extra().amount()) + ",\"refund\":" + n(b.refund().amount()) + ",\"method\":" + q(b.paymentMethod()) + "}");
            }
            return "{\"bookings\":" + arr(v) + "}";
        }
        if (p == "/api/admin/report") {  // hai cách xem: theo NGÀY THU TIỀN (pay) và theo NGÀY NHẬN PHÒNG, gồm cả ngày sắp tới (stay)
            auto key = [](const Date& d, int m) { std::ostringstream o; o << d.year(); if (m >= 1) o << '-' << std::setfill('0') << std::setw(2) << d.month(); if (m == 2) o << '-' << std::setw(2) << d.day(); return o.str(); };
            std::map<std::string, long long> rev[3], rs[3];
            int inhouse = 0, arrive = 0, depart = 0;
            const Date t = h_.today();
            for (const auto& x : h_.transactions()) for (int m = 0; m < 3; ++m) rev[m][key(x.date, m)] += x.amount.amount();
            for (const auto& b : h_.bookings()) {
                long long net = b.totalPaid().amount() + b.extra().amount() - b.refund().amount();  // hủy: còn lại 30% giữ lại
                if (net != 0) for (int m = 0; m < 3; ++m) rs[m][key(b.checkIn(), m)] += net;
                if (b.status() == BookingStatus::CheckedIn) { ++inhouse; if (b.checkOut() == t) ++depart; }
                if (b.status() == BookingStatus::Confirmed && b.checkIn() == t) ++arrive;
            }
            auto pt = [](const std::string& k, long long v) { return "{\"k\":" + q(k) + ",\"v\":" + n(v) + "}"; };
            auto mk = [&](std::map<std::string, long long>* rv) {  // mới/xa nhất ở đầu: 180 ngày tới ... hôm nay ... 365 ngày trước
                std::vector<std::string> dv, mv, yv;
                for (int i = -180; i < 365; ++i) { Date d = t - i; dv.push_back(pt(d.toString(), rv[2][key(d, 2)])); }
                for (int k = -12; k < 36; ++k) {
                    int mo = t.month() - k, yr = t.year();
                    while (mo <= 0) { mo += 12; --yr; }
                    while (mo > 12) { mo -= 12; ++yr; }
                    mv.push_back(pt((mo < 10 ? "0" : "") + n(mo) + "/" + n(yr), rv[1][key(Date(1, mo, yr), 1)]));
                }
                int y0 = t.year() - 2;
                if (!rv[0].empty()) y0 = std::min(y0, std::stoi(rv[0].begin()->first));
                for (int yr = t.year() + 2; yr >= y0; --yr) yv.push_back(pt(n(yr), rv[0][n(yr)]));
                return "\"days\":" + arr(dv) + ",\"months\":" + arr(mv) + ",\"years\":" + arr(yv);
            };
            return "{\"kpi\":{\"day\":" + n(rev[2][key(t, 2)]) + ",\"month\":" + n(rev[1][key(t, 1)]) + ",\"year\":" + n(rev[0][key(t, 0)]) + ",\"occ\":" + std::to_string(h_.occupancyRate(t)) +
                   ",\"inhouse\":" + n(inhouse) + ",\"arr\":" + n(arrive) + ",\"dep\":" + n(depart) + "},\"off\":{\"days\":180,\"months\":12,\"years\":2},\"pay\":{" + mk(rev) + "},\"stay\":{" + mk(rs) + "}}";
        }
        if (p == "/api/admin/book") {  // lễ tân đặt trước / cho khách ở luôn (now=1)
            std::string ph = util::trim(P("phone"));
            Customer* c = h_.findCustomerByPhone(ph);
            int cid = c ? c->id() : h_.registerCustomer(P("name"), ph, P("email").empty() ? "khachle@hotel.vn" : P("email"), P("idCard"));
            int id = h_.book(cid, I("room"), D("in"), D("out"), I("guests"), static_cast<size_t>(r.param("pay").empty() ? 0 : I("pay")));
            if (P("now") == "1") h_.checkIn(id);
            return "{\"id\":" + n(id) + "}";
        }
        if (p == "/api/admin/quote") {  // báo giá để khách thanh toán trước
            Invoice inv = h_.quote(h_.findCustomerByPhone(util::trim(P("phone"))), I("room"), D("in"), D("out"), static_cast<size_t>(I("pay")));
            std::ostringstream o;
            o << inv;
            return "{\"invoice\":" + q(o.str()) + ",\"total\":" + n(inv.total().amount()) + "}";
        }
        if (p == "/api/admin/checkin") { h_.checkIn(I("id")); return ok; }
        if (p == "/api/admin/cancel") return "{\"refund\":" + n(h_.cancel(I("id")).amount()) + "}";
        if (p == "/api/admin/service") { h_.addService(I("id"), I("service"), I("qty")); return ok; }
        if (p == "/api/admin/preview") return text(h_.previewInvoice(I("id"), static_cast<size_t>(I("pay"))));
        if (p == "/api/admin/checkout") return text(h_.checkOut(I("id"), static_cast<size_t>(I("pay"))));
        if (p == "/api/admin/maint") { h_.setMaintenance(I("room"), P("on") == "1"); return ok; }
        throw HotelException("Không tìm thấy chức năng này.");
    }

    std::string route(const HttpRequest& r) {
        const std::string& p = r.path;
        auto P = [&](const char* k) { return r.param(k); };
        auto I = [&](const char* k) { return std::stoi(r.param(k)); };
        auto D = [&](const char* k) { Date d; if (!Date::parse(r.param(k), d)) throw HotelException("Ngày không hợp lệ (dd/mm/yyyy)."); return d; };
        const std::string ok = "{\"ok\":true}";

        if (p == "/api/info") {
            std::vector<std::string> sv, pv;
            for (const auto& s : h_.services()) sv.push_back("{\"id\":" + n(s->id()) + ",\"name\":" + q(s->name()) + ",\"price\":" + n(s->price().amount()) + ",\"unit\":" + q(s->unit()) + "}");
            for (const auto& x : h_.payments()) pv.push_back("{\"name\":" + q(x->name()) + ",\"fee\":" + n(std::lround(x->feeRate() * 100)) + "}");
            return "{\"name\":" + q(h_.name()) + ",\"today\":" + q(h_.today().toString()) + ",\"services\":" + arr(sv) + ",\"payments\":" + arr(pv) + "}";
        }
        if (p == "/api/date") { h_.setToday(D("date")); return ok; }
        if (p == "/api/login") {
            Customer* c = h_.findCustomerByPhone(P("phone"));
            if (!c) throw HotelException("Chưa có tài khoản với số điện thoại này. Hãy đăng ký.");
            return login('c', c->id(), c->name());
        }
        if (p == "/api/register") {
            int id = h_.registerCustomer(P("name"), P("phone"), P("email"), P("idCard"));
            return login('c', id, h_.findCustomer(id)->name());
        }
        if (p == "/api/admin/login") {
            if (!h_.adminLogin(P("password"))) throw HotelException("Sai mật khẩu quản lý.");
            return login('a', 0, "Quản lý");
        }
        if (p == "/api/map") {
            Date d = D("date");
            std::vector<std::string> v;
            for (const auto& rm : h_.rooms())
                v.push_back("{\"n\":" + n(rm->number()) + ",\"f\":" + n(rm->floor()) + ",\"c\":" + q(rm->shortCode()) + ",\"s\":" + n(static_cast<int>(h_.statusOn(*rm, d))) + "}");
            return "{\"rooms\":" + arr(v) + "}";
        }
        if (p == "/api/search") {
            SearchCriteria sc;
            sc.checkIn = D("in");
            sc.checkOut = D("out");
            if (sc.checkIn < h_.today()) throw HotelException("Ngày nhận phòng không được ở trong quá khứ (hôm nay là " + h_.today().toString() + ").");
            if (!(sc.checkIn < sc.checkOut)) throw HotelException("Ngày trả phòng phải sau ngày nhận phòng.");
            sc.guests = I("guests"); sc.tier = I("tier"); sc.bed = I("bed");
            int nights = sc.checkOut - sc.checkIn;
            std::vector<std::string> v;
            for (const Room* rm : h_.search(sc)) {
                int cnt = 0;
                double rt = h_.roomRating(rm->number(), cnt);
                v.push_back("{\"n\":" + n(rm->number()) + ",\"tier\":" + q(rm->tierName()) + ",\"bed\":" + q(rm->bedName()) + ",\"cap\":" + n(rm->capacity()) +
                            ",\"price\":" + n(rm->basePrice().amount()) + ",\"total\":" + n(rm->calculateCharge(nights).amount()) + ",\"amen\":" + q(rm->amenities()) +
                            ",\"rating\":" + std::to_string(rt) + ",\"cnt\":" + n(cnt) + "}");
            }
            return "{\"nights\":" + n(nights) + ",\"rooms\":" + arr(v) + "}";
        }
        if (p == "/api/dashboard") {  // ---- khu vực quản lý ----
            who(r, 'a');
            std::vector<std::string> mv, tv, cv;
            for (const auto& kv : h_.revenueByMonth()) mv.push_back("{\"k\":" + q(kv.first) + ",\"v\":" + n(kv.second.amount()) + "}");
            for (const auto& kv : h_.revenueByTier()) tv.push_back("{\"k\":" + q(kv.first) + ",\"v\":" + n(kv.second.amount()) + "}");
            for (const auto& kv : h_.customers()) cv.push_back("{\"name\":" + q(kv.second.name()) + ",\"phone\":" + q(kv.second.phone()) + ",\"tier\":" + q(kv.second.tier()) + ",\"points\":" + n(kv.second.points()) + "}");
            return "{\"total\":" + n(h_.totalRevenue().amount()) + ",\"occ\":" + std::to_string(h_.occupancyRate(h_.today())) + ",\"rating\":" + std::to_string(h_.averageRating()) +
                   ",\"reviews\":" + n(static_cast<long long>(h_.reviews().size())) + ",\"bookings\":" + n(static_cast<long long>(h_.bookings().size())) +
                   ",\"months\":" + arr(mv) + ",\"tiers\":" + arr(tv) + ",\"customers\":" + arr(cv) + "}";
        }
        if (p.rfind("/api/admin/", 0) == 0) { who(r, 'a'); return adminRoute(r); }
        // ---- các thao tác của khách hàng (yêu cầu đăng nhập) ----
        int cid = who(r, 'c');
        if (p == "/api/bookings") {
            std::vector<std::string> v;
            for (const Booking* b : h_.bookingsOf(cid)) {
                const Room* rm = h_.findRoom(b->roomNumber());
                v.push_back("{\"id\":" + n(b->id()) + ",\"room\":" + n(b->roomNumber()) + ",\"tier\":" + q(rm ? rm->tierName() : "?") + ",\"bed\":" + q(rm ? rm->bedName() : "?") +
                            ",\"in\":" + q(b->checkIn().toString()) + ",\"out\":" + q(b->checkOut().toString()) + ",\"status\":" + n(static_cast<int>(b->status())) +
                            ",\"statusName\":" + q(Booking::statusName(b->status())) + ",\"aIn\":" + q(b->actualIn().toString()) + ",\"aOut\":" + q(b->actualOut().toString()) +
                            ",\"paid\":" + n(b->totalPaid().amount()) + ",\"est\":" + n(rm ? rm->calculateCharge(b->nights()).amount() : 0) +
                            ",\"reviewed\":" + (h_.hasReview(b->id()) ? "true" : "false") + "}");
            }
            return "{\"bookings\":" + arr(v) + "}";
        }
        if (p == "/api/book") { return "{\"id\":" + n(h_.book(cid, I("room"), D("in"), D("out"), I("guests"), static_cast<size_t>(r.param("pay").empty() ? 0 : I("pay")))) + "}"; }
        if (p == "/api/checkin") { own(cid, I("id")); h_.checkIn(I("id")); return ok; }
        if (p == "/api/cancel") { own(cid, I("id")); return "{\"refund\":" + n(h_.cancel(I("id")).amount()) + "}"; }
        if (p == "/api/service") { own(cid, I("id")); h_.addService(I("id"), I("service"), I("qty")); return ok; }
        if (p == "/api/preview") { own(cid, I("id")); return text(h_.previewInvoice(I("id"), static_cast<size_t>(I("pay")))); }
        if (p == "/api/checkout") { own(cid, I("id")); return text(h_.checkOut(I("id"), static_cast<size_t>(I("pay")))); }
        if (p == "/api/review") { own(cid, I("id")); h_.addReview(I("id"), I("c"), I("s"), I("f"), P("comment")); return ok; }
        throw HotelException("Không tìm thấy chức năng này.");
    }

    static HttpResponse page(const char* file) {
        HttpResponse res;
        res.type = "text/html; charset=utf-8";
        std::ifstream f(file, std::ios::binary);
        if (!f) { res.status = 404; res.body = "Không tìm thấy file giao diện trong thư mục web. Hãy chạy chương trình từ thư mục project (nơi có thư mục web)."; return res; }
        std::ostringstream ss;
        ss << f.rdbuf();
        res.body = ss.str();
        return res;
    }

public:
    explicit Api(Hotel& h) : h_(h), rng_(std::random_device{}()) {}

    HttpResponse handle(const HttpRequest& r) {
        if (r.path == "/" || r.path == "/index.html") return page("web/index.html");
        if (r.path == "/admin") return page("web/admin.html");
        HttpResponse res;
        try {
            if (r.path.rfind("/api/", 0) != 0) throw HotelException("Không tìm thấy trang.");
            res.body = route(r);
        } catch (const HotelException& e) {
            res.status = 400;
            res.body = "{\"error\":" + q(e.what()) + "}";
        } catch (const std::exception&) {
            res.status = 400;
            res.body = "{\"error\":\"Dữ liệu gửi lên không hợp lệ.\"}";
        }
        return res;
    }
};

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    int port = argc > 1 ? std::atoi(argv[1]) : 8080;
    try {
        Hotel hotel("SUNRISE HOTEL");
        Api api(hotel);
        std::cout << "Web server đang chạy. Mở trình duyệt và vào: http://localhost:" << port << "\n(Nhấn Ctrl+C để dừng)\n";
        HttpServer(port, [&api](const HttpRequest& r) { return api.handle(r); }).run();
    } catch (const std::exception& e) {
        std::cerr << "Lỗi: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
