#include "sample.h"
#include <cstdio>
#include <QSet>

namespace {
QJsonObject fact(double value, const char* unit = nullptr) {
    QJsonObject row{{"value",value}};
    if (unit) row["unit"] = unit;
    return row;
}
places::Vec vec(const QJsonValue& v) {
    const auto p = v.toArray();
    return {p[0].toDouble(),p[1].toDouble(),p[2].toDouble()};
}
}

int main() {
    using namespace places;
    using debris::sample;
    int failures = 0;
    const auto check = [&](bool ok, const char* test) {
        if (!ok && ++failures <= 10) std::fprintf(stderr,"Failed: %s\n",test);
    };
    // Resolved rows may round the diameter and population independently.
    const QJsonObject star{{"id","source"},{"kind","star"},{"seed",0},{"mass",fact(234191,"earth")}};
    const QJsonObject belt{{"id","belt"},{"kind","belt"},{"parent","source"},
        {"inner",fact(219292000,"km")},{"outer",fact(419272000,"km")},{"mass",fact(.00114425,"earth")},
        {"ice",fact(.431155)},{"largest",fact(1625580,"m")},{"bodies",fact(2642510)},
        {"eccentricity",fact(.0854608)},{"inclination",fact(2.44827,"degree")}};
    const auto base = sample(belt,star,0), fewer = sample(belt,star,0,11);
    const auto many = base["members"].toArray(), few = fewer["members"].toArray();
    check(base == sample(belt,star,0) && base["frame"] == "parent" && base["parent"] == "source", "repeatable parent frame");
    check(many.size() == 256 && few.size() == 11 && many[0]["diameterM"] == 1625580 &&
          many[0]["id"] == "belt.d1" && many[0]["weight"] == 1, "budget and largest diameter");
    for (int i=0; i<few.size(); ++i) {
        auto a = many[i].toObject(), b = few[i].toObject();
        a.remove("weight"), b.remove("weight");
        check(a == b, "a larger budget only refines the represented population");
    }
    const double tau = base["opticalDepth"].toDouble();
    check(std::abs(tau/7.451286759828154e-11 - 1) < 1e-10 && base["opticalDepth"] == fewer["opticalDepth"],
          "normal cross section of the full resolved size law");
    check(std::abs(base["densityKgM3"].toDouble()-1519.15255) < .001,"specific volumes of ice and rock");
    qint64 total = 0;
    QSet<QString> ids;
    const auto epoch = sample(belt,star,-1.e12);
    for (const auto member : epoch["members"].toArray()) {
        const auto o = member.toObject();
        ids.insert(o["id"].toString());
        const auto p = vec(o["positionM"]), v = vec(o["velocityMps"]);
        const auto weight = o["weight"].toInteger();
        total += weight;
        const auto d = o["diameterM"].toDouble();
        check(weight > 0 && weight <= 2642510 && d >= 1000 && d <= 1625580, "bounded representative");
        const double r = length(p), mu = stars::physics::G*stars::physics::earthMass*234191;
        const double a = 1/(2/r-dot(v,v)/mu);
        const double e = length(cross(v,cross(p,v))*(1/mu) - p*(1/r));
        check(a*(1-e) >= base["innerM"].toDouble()-.01 && a*(1+e) <= base["outerM"].toDouble()+.01,
              "periapsis and apoapsis remain inside the belt");
        check(std::abs(2*pi*std::sqrt(a*a*a/mu)/o["periodS"].toDouble()-1) < 1.e-10,"Kepler period and velocity");
    }
    check(ids.size() == 256 && total == 2642510 && base["opticalDepth"] == epoch["opticalDepth"], "unique ids, exact census");
    const auto at = [&](double seconds) { return vec(sample(belt,star,seconds,2)["members"][0]["positionM"]); };
    check(length((at(10)-at(-10))*.05-vec(many[0]["velocityMps"])) < .001, "velocity differentiates the signed orbit");
    check(length(at(many[0]["periodS"].toDouble())-at(0)) < .01, "return after one period");
    auto changed = star;
    changed["seed"] = 1;
    check(sample(belt,changed,0)["members"][0]["positionM"] != many[0]["positionM"],"different seed changes orbital draws");
    changed = star;
    changed["mass"] = fact(4*234191,"earth");
    const auto fast = sample(belt,changed,0)["members"][0].toObject();
    check(fast["positionM"] == many[0]["positionM"] &&
          std::abs(fast["periodS"].toDouble()*2-many[0]["periodS"].toDouble()) < .01, "stellar mass sets time scale");
    auto edited = belt;
    edited["eccentricity"] = fact(0);
    edited["inclination"] = fact(0,"degree");
    const auto circle = sample(edited,star,0,2)["members"][0].toObject();
    const auto p = vec(circle["positionM"]), v = vec(circle["velocityMps"]);
    check(p[1] == 0 && v[1] == 0 && cross(p,v)[1] > 0, "prograde in the shared XZ plane");
    edited["bodies"] = fact(4);
    edited["largest"] = fact(2000,"m");
    edited["mass"] = fact(3e-12,"earth");
    const auto full = sample(edited,star,0);
    check(full["members"].toArray().size() == 4, "no replicas when budget exceeds population");
    edited["bodies"] = fact(0);
    edited["largest"] = fact(500,"m");
    const auto empty = sample(edited,star,0);
    check(empty["opticalDepth"] == 0 && empty["members"].isArray() && empty["members"].toArray().isEmpty(),
          "no kilometre bodies means zero resolved coverage");
    edited.remove("bodies");
    check(sample(edited,star,0).contains("refused"),"unknown population differs from zero");
    edited = belt;
    edited["inner"] = fact(100,"m");
    check(sample(edited,star,0).contains("refused"),"wrong units");
    changed.remove("seed");
    check(sample(belt,changed,0).contains("refused"),"missing seed");
    check(sample(belt,star,NAN).contains("refused") && sample(belt,star,0,1).contains("refused") &&
          sample(belt,star,0,1025).contains("refused"),"invalid epoch and bounds");
    return failures != 0;
}
