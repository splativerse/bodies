#include "rows.h"
#include "climate.h"
#include "site.h"
#include "../system/physics.h"
#include <cstdio>

using namespace graph;
namespace {

// The climate is worked out once for a body, by the first row that needs it. That is
// `settled`, which hands the whole of it on.
Value workedOut(Ask& a) {
    if (!a.value("sea").is()) return Value::nothing(a.value("sea").none);
    climate::Body b;
    // A moon has the year of its planet, and light comes from the star.
    const Entry* planet = &a.self();
    while (planet->parent->parent) planet = planet->parent;
    // Ask::number maps missing to zero. Zero tilt and circularity are
    // physical inputs, while a missing period cannot define a model step.
    for (const auto* name : {"period","eccentricity"})
        if (!a.valueOf(*planet,name).is()) return Value::nothing(a.valueOf(*planet,name).none);
    for (const auto* name : {"tilt","light","day"})
        if (!a.value(name).is()) return Value::nothing(a.value(name).none);
    b.period = a.of(*planet, "period");
    b.light = a("light"), b.eccentricity = a.of(*planet, "eccentricity"), b.tilt = a("tilt"), b.day = a("day"), b.gravity = a("gravity");
    b.faces = !a.value("sun-day").is(), b.star = a.root("temperature");
    const bool air = a.value("pressure").is();
    b.pressure = air ? a("pressure") : 0;
    if (air) b.nitrogen = a("nitrogen"), b.carbonDioxide = a("carbon-dioxide"), b.methane = a("methane"), b.airWeight = a("air-weight");
    b.sea = a("sea"), b.volcanoes = a("volcanoes"), b.warm = a.value("start").text == "warm";
    if (a.value("sea-of").is()) b.falls = a.value("sea-of").text;
    auto all = std::make_shared<climate::Climate>(climate::climateFacing(b));
    if (!all->outside.empty()) return Value::nothing(all->outside);
    a.note(!all->note.empty(), all->note);
    Value v = all->settled ? "yes" : "no";
    v.whole = std::move(all);
    return v;
}
// What the model gives for a body that turns under its star, for one that always faces it, or for both. The other gets the reason.
enum Holds { Turning, Facing, Both };
constexpr const char* byAngle = "one side always faces the star, so nothing goes by latitude. The row from-noon has the warmth by angle";
template <typename Read> std::function<Value(Ask&)> from(Read read, Holds holds = Both, const char* why = byAngle) {
    return [=](Ask& a) -> Value {
        const Value& v = a.value("settled");
        if (!v.is()) return Value::nothing(v.none);
        if (!v.whole) return Value::nothing("settled was stated, so nothing was worked out");
        const auto& c = *static_cast<const climate::Climate*>(v.whole.get());
        if (holds == (c.faces() ? Turning : Facing)) return Value::nothing(why);
        a.note(!v.note.empty(), v.note);
        return read(c);
    };
}
// The word for water, where a climate is known. Without one, the word by light stays.
Value waterThen(Ask& a, const Value& byLight) {
    const Value& settled = a.value("settled");
    if (!byLight.is() || !settled.is() || !settled.whole) { if (byLight.is() && !settled.is()) a.say("by light alone, since there is no climate: " + settled.none); return byLight; }
    a.note(false, "");
    if (byLight.text == "boils away") { a.say("this light boils a sea away, so the climate is that of dry ground"); return byLight; }
    const auto& c = *static_cast<const climate::Climate*>(settled.whole.get());
    const auto& pressure = a.value("climate-pressure");
    const auto& mean = a.value("warmth");
    if (!pressure.is() || pressure.isText || !pressure.list.empty() || !std::isfinite(pressure.number) || pressure.number < 0 ||
        !mean.is() || mean.isText || !mean.list.empty() || !std::isfinite(mean.number) || mean.number <= 0)
        return Value::nothing("Need modeled surface pressure and temperature");
    const double air = pressure.number, warmth = mean.number;
    if (air * 1e5 < climate::water.pressure) {
        // Dry worlds retain the historical liquid-suitability class. With
        // a sea inventory the same word would assert a solid reference.
        if (a("sea") == 0)
            return a.say("by the climate: no liquid is stable below triple pressure. No sea is present."), "frozen";
        if (climate::water.at(warmth, air * 1e5) == climate::Substance::Gas)
            return a.say("by the climate: ice sublimates at the modeled mean. Water is vapor."), "boils away";
        return a.say("by the climate: ice is stable below triple pressure at the modeled mean"), "frozen";
    }
    const double boils = 1 / (1 / 373.15 - 8.314 * std::log(air / 1.01325) / 40700); // heat of vaporization, J/mol
    if (warmth > boils && !c.faces()) return a.say("by the climate: under this air water boils above " + std::to_string(int(boils)) + " K"), "boils away";
    if (c.faces()) {
        if (c.fromNoon[0] <= climate::water.triple) return a.say("by the climate: even under the star the mean lies below freezing"), "frozen";
        if (std::isnan(c.thawed)) return a.say("by the climate: in an eye under the star. How large it is, is not known"), "may be liquid";
        char text[120]; std::snprintf(text, sizeof text, "by the climate: in an eye under the star, on %.2g of the ground", c.thawed);
        return a.say(text), "may be liquid";
    }
    if (c.warmest <= 273.15) return a.say("by the climate: it freezes the whole year, at every latitude"), "frozen";
    char text[120]; const double white = a("white");
    if (white > .9) return std::snprintf(text, sizeof text, "by the climate: %.2g of it is white in the mean of the year", white), a.say(text), "frozen";
    if (*std::max_element(c.latitudes.begin(), c.latitudes.end()) > 273.15) return a.say("by the climate: at some latitudes the mean of the year lies above freezing"), "may be liquid";
    std::snprintf(text, sizeof text, "by the climate: the mean of the year lies below freezing, but summers thaw it. %.2g of it is white in the mean", white);
    return a.say(text), "may be liquid";
}
Value known(const climate::Climate& c, double share) { return c.noEye.empty() ? Value(share) : Value::nothing(c.noEye); }
template <size_t n> std::vector<double> list(const std::array<double, n>& a) { return {a.begin(), a.end()}; }

const climate::Climate* landSolution(Graph& graph, Entry& host, double& radiusM, std::string& reason) {
    const auto unknown = [&](const std::string& why) {
        reason = why;
        return nullptr;
    };
    // Only our own rule can supply the typed payload behind settled.whole.
    const auto* rule = graph.module.rule(host.kind, "settled");
    const auto* solve = rule ? rule->work.target<decltype(&::workedOut)>() : nullptr;
    if (!solve || *solve != &::workedOut || !graph.there(host)) return unknown("No Bodies seasonal solver for this host");
    if (graph.get(host, "ground").text != "yes" || graph.get(host, "sea-of").text != "water")
        return unknown("Seasonal land estimate requires exposed ground and water seas");
    const auto& result = graph.get(host, "settled");
    if (!result.is()) return unknown(result.none);
    if (!result.whole || result.text != "yes") return unknown("No converged seasonal climate solution");
    const auto& c = *static_cast<const climate::Climate*>(result.whole.get());
    if (!c.seasonal) return unknown("No latitude seasons for this climate or sea coverage");
    // Graph rows are rounded to six significant digits, the solver keeps full precision.
    const auto& pressure = graph.get(host, "climate-pressure");
    if (!pressure.is() || !(pressure.number > 0) || !std::isfinite(pressure.number) ||
        std::abs(pressure.number - c.pressure) > 1e-5 * c.pressure)
        return unknown("Climate pressure conflicts with the seasonal solution");
    const auto& radius = graph.get(host, "radius");
    radiusM = radius.number * stars::physics::earthRadius;
    if (!radius.is() || !std::isfinite(radiusM) || radiusM <= 0) return unknown("Missing physical climate resolution");
    return &c;
}

} // namespace

std::optional<climate::ParcelSeason> climate::parcelSeason(Graph& graph, Entry& host, double latitudeDeg, std::string& reason,
                                                           std::optional<double> springRad) {
    reason.clear();
    if (!(latitudeDeg >= -90 && latitudeDeg <= 90) || std::fmod(latitudeDeg, 10) != 0) {
        reason = "Need a latitude on the 10 degree climate grid";
        return std::nullopt;
    }
    const auto grid = parcelGrid(graph,host,reason,springRad);
    if (!grid) return std::nullopt;
    return (*grid)[(int(latitudeDeg)+90)/10];
}

std::optional<climate::ParcelGrid> climate::parcelGrid(Graph& graph, Entry& host, std::string& reason,
                                                       std::optional<double> springRad) {
    reason.clear();
    double radiusM;
    const auto* c = landSolution(graph, host, radiusM, reason);
    if (!c) return std::nullopt;
    const auto& land = *c->seasonal;
    const auto& carbon = graph.get(host, "climate-carbon-dioxide");
    if (!carbon.is() || carbon.isText || !carbon.list.empty() || !std::isfinite(carbon.number) ||
        std::abs(carbon.number - c->carbonDioxide) > 1e-5 * c->carbonDioxide) {
        reason = "Carbon dioxide conflicts with the seasonal solution";
        return std::nullopt;
    }
    const auto& state = graph.get(host, "water").text;
    if (graph.get(host, "air").text != "can stay" || !(land.forcing.sea > 0 && land.forcing.sea < 1) ||
        (state != "frozen" && state != "may be liquid")) {
        reason = "Need retained air, exposed land and a water reservoir";
        return std::nullopt;
    }
    // The molecular rule checks that the initial dry fractions and mass
    // agree. The lift itself uses only the climate-adjusted carrier.
    const auto* column = graph.module.rule(host.kind, "gas-column") ? &graph.get(host, "gas-column") : nullptr;
    if (!column || !column->is() || column->origin != graph::Origin::Follows || !(column->number > 0)) {
        reason = "Need a consistent initial dry carrier";
        return std::nullopt;
    }
    const auto& gravity = graph.get(host, "gravity");
    auto forcing = land.forcing;
    constexpr int bands = Climate::places-1;
    ParcelGrid grid;
    for (int i = 0; i <= bands; ++i)
        grid[i] = {10*i-90, radiusM, gravity.number, radiusM * stars::physics::pi / bands,
                   forcing.pressure, forcing.carbon, forcing.molar*1000, forcing.heat, land.parcels[i]};
    if (!springRad) return grid;

    // Preserve the catalogue's carbon balance and vary the seasonal forcing
    // only. Graph light is the annual mean. Model::light needs flux at a.
    if (!std::isfinite(*springRad) || !(forcing.round >= 0 && forcing.round <= maxSeasonalEccentricity)) {
        reason = "No supported orbital season";
        return std::nullopt;
    }
    forcing.nearest = -*springRad * 360/tau;
    forcing.light *= std::sqrt(1 - forcing.round*forcing.round);
    Model model(forcing,{},bands,ParcelYear{}.size());
    const auto result = model.run();
    if (!result.settled || !std::isfinite(result.mean) || result.mean > 330) {
        reason = "No converged seasonal solution within the sea model at this orbital orientation";
        return std::nullopt;
    }
    for (int i = 0; i <= bands; ++i) {
        auto& season = grid[i];
        const Band& a = result.bands[std::max(0,i-1)];
        const Band& b = result.bands[std::min(bands-1,i)];
        for (size_t step=0; step<season.starts.size(); ++step) {
            const double temperature = (a.land[step]+b.land[step])/2;
            season.starts[step] = {temperature,model.initialVaporPa(temperature),(a.frost[step]+b.frost[step])/2 > 1};
        }
    }
    return grid;
}

climate::Season climate::landSeason(Graph& graph, Entry& host, double latitudeDeg, double groundM) {
    const auto unknown = [](const std::string& why) -> Season {
        const auto missing = Observation::absent(Status::Unknown, why);
        return {missing, missing, missing, missing};
    };
    if (!(latitudeDeg >= -90 && latitudeDeg <= 90 && groundM >= 0 && groundM <= (Climate::heights - 1) * Climate::rise))
        return unknown("Outside the seasonal land grid (latitude -90 to 90 degrees, height 0 to 12000 m)");
    std::string reason;
    double radiusM;
    const auto* solution = landSolution(graph, host, radiusM, reason);
    if (!solution) return unknown(reason);
    const auto& c = *solution;
    const auto& land = *c.seasonal;
    const double resolution = radiusM * stars::physics::pi / (Climate::places - 1);

    const double x = (latitudeDeg / 180 + .5) * (Climate::places - 1), y = groundM / Climate::rise;
    const int i = std::min(int(x), Climate::places - 2);
    const double u = x - i;
    int months = 0;
    double heat = 0, light = 0, falls = 0;
    for (int m = 0; m < 12; ++m) {
        const double t = landMonth(c.months, x, y, m), p = landMonth(land.pressurePa, x, y, m);
        const double flux = (1 - u) * land.incidentWm2[i][m] + u * land.incidentWm2[i + 1][m];
        if (!(t > 0 && p > 0 && flux >= 0) || !std::isfinite(t + p + flux))
            return unknown("Incomplete seasonal land column");
        if (water.at(t, p) != Substance::Liquid) continue;
        ++months;
        heat += t;
        light += flux;
        falls += potentialFalls(water.full(t), land.forcing.sea, Constants{}.falls);
    }
    const auto estimate = [&](double value, const char* meaning) {
        Observation obs(value);
        obs.resolutionM = resolution;
        obs.validity = std::string("Bodies settled land climate, 10 degree latitude, 500 m height, liquid-water twelfths. ") + meaning;
        if (!c.note.empty()) obs.validity += ". " + c.note;
        return obs;
    };
    const auto fraction = estimate(months / 12., "Fraction at monthly land temperature and pressure");
    if (!months) {
        const auto empty = Observation::absent(Status::Inapplicable, "No liquid-water months to average");
        return {empty, empty, fraction, empty};
    }
    return {estimate(heat / months, "Mean temperature at ground height"),
            estimate(light / months, "Mean horizontal incident shortwave at sea level, nights included"),
            fraction, estimate(falls / months, "Potential precipitation per 86400 s from vapor pressure and global sea share")};
}

void addClimate(Module& to, Kinds kinds) {
    using climate::Climate;
    constexpr const char* underStar = "one side always faces the star. Clouds gather under it, and the model does not know how many";
    const auto add = [&](const char* name, const char* unit, const char* origin, std::function<Value(Ask&)> work) { to.rules.push_back({name, unit, kinds, origin, std::move(work), {}, "climate"}); };
    add("start", "", "odds: warm or white, evenly, a free choice. For the same light and air both may last. Where carbon dioxide follows the warmth it does not matter", [](Ask& a) { return a.dice() < .5 ? "warm" : "white"; });
    add("settled", "", "do the years repeat: light by latitude and season in balance with warmth, ice and air (climate)", workedOut);
    add("warmth", "K", "of the ground at the height of the sea, the mean of ball and year", from([](const Climate& c) { return c.warmth; }));
    add("latitudes", "K", "the same for 19 latitudes, each 10 degrees from the south pole to the north", from([](const Climate& c) { return list(c.latitudes); }, Turning));
    add("from-noon", "K", "the same where one side always faces the star, for 19 angles, each 10 degrees from the point under the star to the one opposite", from([](const Climate& c) { return list(c.fromNoon); }, Facing, "it turns under its star. The row latitudes has the warmth"));
    add("thawed", "", "where one side always faces the star: share of the ground where the mean lies above freezing, an eye under the star", from([](const Climate& c) { return known(c, c.thawed); }, Facing, "it turns under its star. The row latitudes has the warmth"));
    add("snow-line", "m", "above it snow outlasts the year, for the same latitudes. null if that is over 12 km", from([](const Climate& c) { return list(c.snowLine); }, Turning));
    add("white", "", "share under snow or ice, the mean of the year", from([](const Climate& c) { return known(c, c.white); }));
    add("cloud", "", "share under cloud", from([](const Climate& c) { return c.cloud; }, Turning, underStar));
    add("freezes", "", "what lies frozen somewhere in the year", from([](const Climate& c) { return Value(c.freezes); }, Turning, "one side always faces the star, and for such a body this is not worked out yet"));
    add("climate-albedo", "", "the light sent back, with this ice and cloud. The row albedo is what is guessed without a climate", from([](const Climate& c) { return c.albedo; }, Turning, underStar));
    add("climate-carbon-dioxide", "bar", "where sea, land and volcanoes are there it follows the warmth, and the row carbon-dioxide is only where it began (Walker, Hays and Kasting 1981)", from([](const Climate& c) { return c.carbonDioxide; }));
    add("climate-pressure", "bar", "of the air with that carbon dioxide", from([](const Climate& c) { return c.pressure; }));
    for (Rule& r : to.rules) if (r.name == "water" && r.kinds & kinds) r.work = [byLight = r.work](Ask& a) {
        const Value v = byLight(a);
        return a.wants("climate") ? waterThen(a, v) : v;
    };
    const auto column = [&](const char* name, const char* unit) { to.columns.push_back({name, unit, false, [=](Graph& g, Entry& e) { return e.kind & kinds && g.get(e, name).is() ? cell(g, e, name) : ""; }, "climate"}); };
    column("warmth", "K"), column("white", ""), column("cloud", "");
}
