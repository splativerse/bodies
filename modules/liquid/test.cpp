#include "shelf.h"
#include <limits>

#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)
int main() {
    // The same height difference with another datum produces the same shelf.
    for (double level : {0., -1500.}) {
        std::vector<double> bed(25, level-3);
        const auto open = liquid::survey(5,2,bed,level);
        CHECK(open.depthM == 3 && open.grade == 0);
        for (int i=0; i<8; ++i) {
            CHECK(open.edge[i]);
            CHECK(std::abs(open.reachM[i] - (i%2 ? std::sqrt(32.) : 4.)) < 1.e-9);
        }
        bed[13] = level + 1; // east island occludes a second wet sample
        bed[2] = level;      // exactly at the southern boundary
        bed[18] = level-1;
        bed[24] = level+1;   // northeast diagonal crossing
        const auto sheltered = liquid::survey(5,2,bed,level);
        CHECK(sheltered.grade == 1);
        CHECK(!sheltered.edge[2] && sheltered.reachM[2] == 1.5);
        CHECK(!sheltered.edge[4] && sheltered.reachM[4] == 4);
        CHECK(!sheltered.edge[1] && std::abs(sheltered.reachM[1]-3*std::sqrt(2.)) < 1.e-9);
        CHECK(sheltered.edge[6] && sheltered.reachM[6] == 4);
        bed[12] = level;
        CHECK(liquid::survey(5,2,bed,level).depthM == 0);
    }
    for (const auto height : {1.,std::numeric_limits<double>::quiet_NaN()}) {
        try { liquid::survey(5,2,std::vector<double>(25,height),0); CHECK(false); }
        catch (const std::invalid_argument&) {}
    }
}
