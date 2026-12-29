#include "exchange.h"
#include <algorithm>
#include <limits>
#include <stdexcept>

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)

// Read pages separately. Nothing beyond the halo is available on the worker.
// Each edge has exactly one owner, including crossings at page corners.
void checkPages(const regolith::Survey& s, int width, bool reverse) {
    const int n = s.side;
    std::vector<regolith::Transfer> assembled(n*n);
    const int pages = (n+width-1)/width;
    double crossing = 0;
    for (int i=0; i<pages*pages; ++i) {
        const int page = reverse ? pages*pages-i-1 : i;
        const int x0 = page%pages*width, y0 = page/pages*width;
        std::vector<double> heights(n*n,std::numeric_limits<double>::quiet_NaN());
        auto loads = heights;
        for (int y=std::max(0,y0-2); y<std::min(n,y0+width+2); ++y)
            for (int x=std::max(0,x0-2); x<std::min(n,x0+width+2); ++x) {
                heights[y*n+x] = s.height[y*n+x];
                if (s.massAreaGrid) loads[y*n+x] = (*s.massAreaGrid)[y*n+x];
            }
        const regolith::Survey part{n,s.pitch,s.gravity,s.massArea,s.friction,s.cohesion,s.sea,
                                    heights,s.massAreaGrid ? &loads : nullptr};
        for (int y=y0; y<std::min(n,y0+width); ++y)
            for (int x=x0; x<std::min(n,x0+width); ++x) {
                const auto owner = part.cell(x,y);
                const auto full = s.cell(x,y);
                CHECK(owner.included == full.included && owner.stock == full.stock);
                CHECK(owner.east == full.east && owner.north == full.north);
                if (x+1 == x0+width) crossing += std::abs(owner.east);
                if (y+1 == y0+width) crossing += std::abs(owner.north);
                assembled[y*n+x] = owner;
            }
    }
    CHECK(crossing > 0);
    auto result = regolith::exchange(s);
    CHECK(result && result->movedKg > 0 && result->movedKg <= result->totalKg);
    double sum = 0;
    for (int i=0; i<n*n; ++i) {
        CHECK(assembled[i].included == result->change[i].has_value());
        if (!assembled[i].included) continue;
        const double net = assembled[i-1].east+assembled[i-n].north-assembled[i].east-assembled[i].north;
        CHECK(net == *result->change[i] && assembled[i].stock+net >= 0);
        sum += net;
    }
    CHECK(std::abs(sum) < result->movedKg*1e-13);
}

void checkInventory() {
    constexpr int n = 5, mid = 2*n+2;
    std::vector<double> z(n*n), loads(n*n);
    regolith::Survey s{n,3,5,0,0,2.5,{},z,&loads};
    // A single loaded square on a 45-degree plane sends to a depleted
    // neighbour. Reverse the slope so the receiver owns the same transfer.
    for (int direction : {1,-1}) {
        for (int i=0; i<n*n; ++i) z[i] = direction*(2-i%n)*s.pitch;
        const double area = 9*std::sqrt(2.);
        CHECK(std::abs(s.area(2,2)-area) < 1e-13);
        loads[mid] = 2;
        const auto pass = regolith::exchange(s);
        const double moved = .25*2*area*(1/std::sqrt(2.)-.25);
        CHECK(pass && std::abs(pass->totalKg-2*area) < 1e-13);
        CHECK(std::abs(pass->movedKg-moved) < 1e-13);
        CHECK(pass->change[mid] == -pass->movedKg);
        CHECK(pass->change[mid+direction] == pass->movedKg);
        loads[mid] = .5; // Same cohesion now arrests the thinner layer.
        const auto thin = regolith::exchange(s);
        CHECK(thin && thin->totalKg > 0 && thin->movedKg == 0);
    }
    for (double bad : {-1.,std::numeric_limits<double>::infinity(),
                       std::numeric_limits<double>::quiet_NaN()}) {
        loads[mid] = bad;
        CHECK(!regolith::exchange(s));
    }
    loads[mid] = 0;
    loads.resize(n*n+1);
    CHECK(!regolith::exchange(s));
    loads.resize(n*n-1);
    CHECK(!regolith::exchange(s));
}

int main() {
    checkInventory();
    constexpr int n = 31;
    std::vector<double> z(n*n);
    regolith::Survey s{n,64,10,300,.12,0,{},z};
    for (int bearing=0; bearing<360; ++bearing) {
        const double a = bearing*std::acos(-1.)/180;
        for (int i=0; i<n*n; ++i)
            z[i] = -.15*s.pitch*(std::cos(a)*(i%n-15)+std::sin(a)*(i/n-15));
        const auto mid = s.cell(15,15);
        const double amount = .25*mid.stock*.03/std::hypot(1.,.15);
        CHECK(std::abs(mid.east-amount*std::cos(a)) < 1e-9);
        CHECK(std::abs(mid.north-amount*std::sin(a)) < 1e-9);
    }
    for (int i=0; i<n*n; ++i) z[i] = 12*std::sin(i*.79)+7*std::cos(i*.1);
    s.sea = -6;
    s.cohesion = 12;
    for (int width : {1,7,16}) for (bool reverse : {false,true}) checkPages(s,width,reverse);
    const auto uniform = regolith::exchange(s);
    std::vector<double> loads(n*n,s.massArea);
    s.massAreaGrid = &loads;
    s.massArea = 0;
    const auto same = regolith::exchange(s);
    CHECK(uniform && same && uniform->change == same->change);
    CHECK(uniform->totalKg == same->totalKg && uniform->movedKg == same->movedKg);
    for (int i=0; i<n*n; ++i) loads[i] = (i%11)*45.;
    for (int width : {1,7,16}) for (bool reverse : {false,true}) checkPages(s,width,reverse);
    s.massAreaGrid = nullptr;
    s.massArea = 300;
    s.cohesion = 4000;
    CHECK(regolith::exchange(s)->movedKg == 0);
    s.massArea = 0;
    CHECK(regolith::exchange(s)->totalKg == 0);
    s.massArea = -1;
    CHECK(!regolith::exchange(s));
    s.massArea = 100;
    z[5] = std::numeric_limits<double>::infinity();
    CHECK(!regolith::exchange(s));
}
