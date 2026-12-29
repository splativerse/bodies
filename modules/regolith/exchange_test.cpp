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
        for (int y=std::max(0,y0-2); y<std::min(n,y0+width+2); ++y)
            for (int x=std::max(0,x0-2); x<std::min(n,x0+width+2); ++x)
                heights[y*n+x] = s.height[y*n+x];
        const regolith::Survey part{n,s.pitch,s.gravity,s.massArea,s.friction,s.cohesion,s.sea,heights};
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

int main() {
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
