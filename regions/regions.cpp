// Climate boundaries, coasts and snow lines. Dry terrain queries
// use the same morphology as plate. See README.md for output formats.
#include "../climate/printed.h"
#include "../climate/table.h"
#include "../looks/ground.h"
#include "lines.h"
#include "standpoint.h"
#include "../modules/surface/terrain.h"
#include <optional>
#include <QFile>
#include <QJsonDocument>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <stdexcept>

namespace {

using terrain::wide;
using terrain::high;
using terrain::latitudeOf;
struct Fineness { const char* name; double least, near; }; // the smallest patch in cells, and how far a point may lie off
constexpr Fineness sets[] = {{"coarse", 60, .9}, {"fine", 6, .2}};

// The ground of Ray's own planet, from a file that the program tools/heights of Ray writes: for each cell, row by row
// from the south pole and from 180 degrees west, the meters above the sea, or that the sea is there.
constexpr int16_t wet = -32768;
// There is one for some shares of sea, in percent, and that without a sea is another planet. 71 is the usual one.
constexpr int made[] = {0, 5, 10, 20, 30, 40, 50, 60, 71, 80, 90, 95};
QString fileFor(int percent, int& shown) {
    shown = made[1];
    for (const int one : made)
        if (percent > 0 ? one > 0 && std::abs(one - percent) < std::abs(shown - percent) : one == 0) shown = one;
    return QStringLiteral(REGIONS_HEIGHTS "/ground-%1.heights").arg(shown, 2, 10, QChar('0'));
}
std::vector<int16_t> groundFrom(const QString& name) {
    const auto wrong = [&](const QString& what) { throw std::runtime_error((name + ": " + what).toStdString()); };
    QFile file(name);
    if (!file.open(QIODevice::ReadOnly)) wrong(file.errorString());
    const auto all = file.readAll();
    const auto at = all.indexOf("\ndata\n");
    if (!all.startsWith("heights 1\nsize 720 360\n") || at < 0) wrong("it does not begin as a file of heights does");
    constexpr qsizetype cells = qsizetype(wide) * high;
    const auto plain = qUncompress(all.mid(at + 6));
    if (plain.size() != 2 * cells) wrong("it is not whole");
    std::vector<int16_t> out(cells);
    uint16_t before = 0; // each holds what it adds to the one before it, first all upper bytes and then all lower ones
    for (qsizetype k = 0; k < cells; ++k) out[size_t(k)] = int16_t(before = uint16_t(before + (uint8_t(plain[k]) << 8 | uint8_t(plain[k + cells]))));
    return out;
}

// What a cell can be. The classes are those of Köppen and Geiger by warmth alone, as if enough fell everywhere in every
// month. Words and colors are those of tools/worldmap/koppen.txt in Ray for the classes without a dry season. `warmth`
// goes from -1 for the coldest to 1 for the warmest, so that all bodies can have them in the same colors.
enum Kind { Sea, Land, EF, ET, Dd, Dc, Db, Da, Cc, Cb, Ca, A };
struct Word { const char *letters, *words, *color; double warmth; };
enum Cover { Bare = Land, White };
constexpr Word words[] = {{"sea", "under the sea", "#26548a", 0}, {"land", "land", "#bdbdbd", 0}, {"EF", "frost", "#737373", -1}, {"ET", "tundra", "#bdbdbd", -.8},
                          {"Dd", "cold, bitter winter", "#224462", -.62}, {"Dc", "cold, cold summer", "#356997", -.46}, {"Db", "cold, warm summer", "#5992c5", -.3}, {"Da", "cold, hot summer", "#9dbfdd", -.14},
                          {"Cc", "temperate, cold summer", "#359749", .2}, {"Cb", "temperate, warm summer", "#59c56e", .42}, {"Ca", "temperate, hot summer", "#9dddaa", .68}, {"A", "tropical", "#c43156", 1}};

Kind classOf(const std::array<double, 12>& celsius) {
    const auto [cold, warm] = std::minmax_element(celsius.begin(), celsius.end());
    const auto mild = std::count_if(celsius.begin(), celsius.end(), [](double t) { return t > 10; });
    if (*cold >= 18) return A;
    if (*warm < 10) return *warm > 0 ? ET : EF;
    const int summer = *warm >= 22 ? 0 : mild >= 4 ? 1 : 2; // hot, warm or cold
    if (*cold > 0) return Kind(Ca - summer);
    return summer == 2 && *cold < -38 ? Dd : Kind(Da - summer);
}
Kind classAt(const climate::Climate& c, double latitude, double height) {
    const double x = std::clamp((latitude / 180 + .5) * (c.places - 1), 0., c.places - 1.001), y = std::clamp(height / c.rise, 0., c.heights - 1.001);
    const int i = int(x), h = int(y);
    const double u = x - i, v = y - h;
    std::array<double, 12> year;
    for (int m = 0; m < 12; ++m) {
        const auto at = [&](int a, int b) { return double(c.months[a][b][m]); };
        year[m] = (1 - u) * ((1 - v) * at(i, h) + v * at(i, h + 1)) + u * ((1 - v) * at(i + 1, h) + v * at(i + 1, h + 1)) - 273.15;
    }
    return classOf(year);
}

// The height in meters from where snow stays all year, as Ray reads it from snowTable() for a forest: below the sea if
// even its shore has it, and far up if nothing has.
double snowFrom(const climate::Climate& c, double latitude) {
    const auto of = [&](int place) {
        const auto share = [&](int h) { return std::round(c.snow[place][h] * 1000) / 1000; }; // the table has three digits
        constexpr double always = .995;
        if (share(0) >= always) return -500.;
        for (int h = 1; h < c.heights; ++h)
            if (share(h) >= always) return c.rise * (h - 1 + (always - share(h - 1)) / (share(h) - share(h - 1)));
        return 20000.;
    };
    const double x = std::clamp(latitude / 180 + .5, 0., 1.) * (c.places - 1);
    const int i = std::min(int(x), c.places - 2);
    return (1 - (x - i)) * of(i) + (x - i) * of(i + 1);
}

double rounded(double x) { return std::round(x * 100) / 100; }

template<class Code>
void boundaries(QJsonObject& out, const regions::Labels& places, const regions::Labels* snow, Code letters) {
    QJsonObject lines[3], poles;
    const auto put = [](QJsonArray& to, const regions::Line& l, const QString& left, const QString& right) {
        QJsonArray points;
        for (const auto& p : l.points) points << QJsonArray{rounded(p[0]), rounded(p[1])};
        to << QJsonObject{{"left", left}, {"right", right}, {"closed", l.closed}, {"points", points}};
    };
    for (const auto& [name, least, near] : sets) {
        QJsonArray outlines, coasts, edges;
        const auto clean = regions::cleaned(places, least);
        for (const auto& l : regions::linesOf(clean, near)) put(l.left == Sea || l.right == Sea ? coasts : outlines, l, letters(l.left), letters(l.right));
        if (snow)
            for (const auto& l : regions::linesOf(regions::cleaned(*snow, least), near))
                if (l.left != Sea && l.right != Sea) put(edges, l, l.left == White ? "snow" : "bare", l.right == White ? "snow" : "bare");
        lines[0][name] = outlines, lines[1][name] = coasts, lines[2][name] = edges;
        poles[name] = QJsonObject{{"south", letters(clean.at(0, 0))}, {"north", letters(clean.at(0, high - 1))}};
    }
    out["outlines"] = lines[0], out["coasts"] = lines[1], out["snow"] = lines[2], out["poles"] = poles;
}

// Fit the palette to the body's relief. Weight by cell area so a polar
// plateau has the same influence as an equatorial plateau of equal size.
QJsonObject reliefLayer(const QJsonObject& metadata, const std::vector<float>& heights,
                        double low, double peak, const QString& climate) {
    regions::Labels bands{wide, high, std::vector<int>(heights.size())};
    double mean = 0, square = 0;
    for (int j = 0; j < high; ++j) {
        const double area = bands.area(j);
        for (int i = 0; i < wide; ++i) {
            const double h = heights[size_t(j) * wide + i];
            mean += h * area;
            square += h * h * area;
        }
    }
    const double sigma = std::sqrt(std::max(0., square - mean * mean));
    if (sigma < 1.) return {}; // a one-metre legend would be misleading
    const double step = std::max(1., std::pow(10., std::floor(std::log10(sigma)) - 1));
    std::array<double, 4> cut;
    for (size_t i = 0; i < cut.size(); ++i)
        cut[i] = step * std::round((mean + (2. * i / 3. - 1.) * sigma) / step);
    for (size_t k = 0; k < heights.size(); ++k)
        bands.cell[k] = 1 + int(std::upper_bound(cut.begin(), cut.end(), heights[k]) - cut.begin());

    constexpr const char* ice[] = {"#283e59", "#415f7a", "#62899e", "#96b5c6", "#d5e6e9"};
    constexpr const char* rock[] = {"#422f37", "#6a443e", "#96634c", "#c88f65", "#edc79b"};
    const auto palette = metadata["material"] == "ice" ? ice : rock;
    const auto name = [](int band) { return "H" + QString::number(band); };
    QJsonArray classes;
    for (const auto& [band, share] : bands.shares()) {
        const double from = band == 1 ? low : cut[band - 2], to = band == 5 ? peak : cut[band - 1];
        const auto words = QString("%1…%2 m").arg(qRound64(from)).arg(qRound64(to));
        classes << QJsonObject{{"letters", name(band)}, {"words", words}, {"share", std::round(share * 1e5) / 1e5},
                               {"color", palette[band - 1]}, {"minM", from}, {"maxM", to}};
    }
    if (classes.size() < 2) return {};
    QJsonObject layer{{"layer", "relief"}, {"body", metadata["body"]}, {"terrain", metadata}, {"unit", "m"},
                      {"classes", classes}, {"says", QJsonArray{"Estimated elevation relative to the reference sphere.", climate}}};
    boundaries(layer, bands, nullptr, name);
    return layer;
}

int run(int count, char** argument) {
    QString id;
    QString file;
    enum Mode { Default, Heights, Terrain, Map, Site } mode = Default;
    double latitude = 0, longitude = 0;
    const auto usage = [] {
        std::fprintf(stderr, "regions BODY [--heights FILE | --terrain | --terrain-map | --terrain-at LAT LON] < BODIES\n");
        return 2;
    };
    for (int i = 1; i < count; ++i) {
        const std::string word = argument[i];
        if (id.isEmpty() && !word.empty() && word[0] != '-') id = QString::fromStdString(word);
        else if (mode != Default) return usage();
        else if (word == "--heights" && i + 1 < count) mode = Heights, file = QString::fromLocal8Bit(argument[++i]);
        else if (word == "--terrain") mode = Terrain;
        else if (word == "--terrain-map") mode = Map;
        else if (word == "--terrain-at" && i + 2 < count) {
            mode = Site;
            bool latOk, lonOk;
            latitude = QString::fromLatin1(argument[++i]).toDouble(&latOk);
            longitude = QString::fromLatin1(argument[++i]).toDouble(&lonOk);
            if (!latOk || !lonOk || !(std::abs(latitude) <= 90 && std::abs(longitude) <= 180)) return usage();
        } else return usage();
    }
    if (id.isEmpty()) return usage();
    QJsonArray bodies;
    QFile in;
    if (!in.open(stdin, QIODevice::ReadOnly)) return std::fprintf(stderr, "nothing to read\n"), 1;
    for (const auto& line : in.readAll().split('\n')) if (const auto b = QJsonDocument::fromJson(line).object(); b.contains("kind")) bodies << b;
    const auto body = climate::printedBody(bodies, id);
    if (body.isEmpty()) return std::fprintf(stderr, "There is no %s.\n", qPrintable(id)), 1;

    const auto cls = climate::printedValue(body, "class").toString();
    const auto stands = looks::groundOf(body);
    const bool solid = stars::standpoint::hasGround(stars::standpoint::fromPrinted(body)) && cls != "giant" && cls != "hulled";
    const auto sea = looks::seaFraction(body);
    const bool dry = stands == looks::Ground::Rock || stands == looks::Ground::Ice;
    std::optional<terrain::Source> generated;
    QJsonObject out{{"body", id}};
    QJsonArray says, reasons, limitations;
    if (mode == Terrain || mode == Map || mode == Site || (mode == Default && solid && sea && *sea == 0)) {
        try {
            generated = terrain::fromPrinted(bodies, body);
        } catch (const std::runtime_error& error) {
            if (mode != Default) throw; // never substitute an explicitly requested survey
            const QString why = "Dry relief unavailable. " + QString::fromUtf8(error.what());
            says << why;
            reasons << why;
        }
    }
    if (generated) {
        if (mode == Map) {
            QFile stream;
            if (!stream.open(stdout, QIODevice::WriteOnly)) throw std::runtime_error("Cannot open terrain output.");
            generated->writeMap(stream);
            if (!stream.flush()) throw std::runtime_error("Cannot finish terrain map.");
            return 0;
        }
        out["terrain"] = generated->metadata;
        if (mode == Site) {
            out["latitudeDeg"] = latitude;
            out["longitudeDeg"] = longitude;
            out["heightM"] = generated->sample(latitude, longitude);
            out["sampling"] = "point";
            std::printf("%s\n", QJsonDocument(out).toJson(QJsonDocument::Compact).constData());
            return 0;
        }
        out["sampling"] = "cell centers";
        out["stepDeg"] = terrain::step;
    }
    out["classes"] = QJsonArray();
    for (const char* what : {"outlines", "coasts", "snow"}) out[what] = QJsonObject{{"coarse", QJsonArray()}, {"fine", QJsonArray()}};
    const auto print = [&](bool climateKnown = false) {
        out["standpoint"] = regions::standpoint(body, out, climateKnown, limitations);
        if (says.isEmpty()) says << out["standpoint"].toObject()["summary"];
        out["says"] = says;
        std::printf("%s\n", QJsonDocument(out).toJson(QJsonDocument::Compact).constData());
        return 0;
    };
    if (!solid) return print();
    if (mode == Default && (!sea || (*sea > 0 && dry))) {
        // A rendering proxy is no evidence for land, ice or water at a site.
        const auto why = !sea ? "Sea coverage is unknown. No land or sea distribution is available."
                              : "The surface model cannot place the reported sea.";
        limitations << why;
        return says << why, print();
    }
    // The thermal model can return a snow table in a vacuum. Atmospheric
    // climate zones are inapplicable there.
    const auto air = climate::printedValue(body, "air").toString();
    const auto c = air == "frozen" ? climate::nothing("the atmosphere has frozen out") :
                   air == "lost" ? climate::nothing("there is no air") : climate::latitudeClimate(bodies, body);
    const bool known = c.outside.empty();
    if (!generated && dry && !(climate::printedValue(body, "pressure").toDouble() > 0))
        return says << "No climate is known: " + QString::fromStdString(c.outside) + ".", print();
    const bool allSea = mode == Default && sea && *sea == 1;
    if (generated) {
        reasons << "The portrait and this map use the same dry relief. Material strength and gravity bound the estimated elevation.";
        if (!known) reasons << "No climate is known: " + QString::fromStdString(c.outside) + ".";
    } else if (allSea) {
        const auto proxy = QString("The sea covers the whole body. Ray uses a %1% sea proxy with artificial coasts.").arg(looks::mostSea);
        limitations << proxy;
        says << proxy;
    } else if (mode == Heights) reasons << "The supplied height grid sets the elevations and coasts.";
    else reasons << "Ray's seed 1 terrain supplies heights and coasts for this map.";
    if (known) {
        reasons << "The climate is that of " + id + ", by latitude and height. How dry a place is, is not known, so no desert, steppe or dry season is shown.";
        if (!c.note.empty()) reasons << "On the climate: " + QString::fromStdString(c.note) + ".";
    }

    const int drawn = dry ? 0 : looks::seaPercent(body);
    int shown = drawn;
    std::vector<int16_t> height;
    if (allSea) height.assign(size_t(wide) * high, wet);
    else if (!generated) height = groundFrom(file.isEmpty() ? fileFor(drawn, shown) : file);
    regions::Labels places{wide, high, std::vector<int>(size_t(wide) * high)}, snow = places;
    std::vector<float> elevations(generated ? places.cell.size() : 0);
    double low = 0, peak = 0;
    for (int j = 0; j < high; ++j) {
        const double latitude = latitudeOf(j), from = known ? snowFrom(c, latitude) : 0;
        for (int i = 0; i < wide; ++i) {
            const size_t k = size_t(j) * wide + i;
            if (!generated && height[k] == wet) { places.cell[k] = snow.cell[k] = Sea; continue; }
            const double elevation = generated ? generated->cell(i, j) : height[k];
            if (generated) {
                elevations[k] = float(elevation);
                if (!k || elevation < low) low = elevation;
                if (!k || elevation > peak) peak = elevation;
            }
            places.cell[k] = known ? classAt(c, latitude, elevation) : Land;
            snow.cell[k] = known && (from < 0 || elevation >= from) ? White : Bare; // below 0: also in basins deeper than the sea
        }
    }

    boundaries(out, places, known ? &snow : nullptr, [](int k) { return words[k].letters; });
    QJsonArray classes;
    auto shares = places.shares();
    for (const auto& [kind, share] : shares) { // the sea first, then from cold to warm, as they stand above
        QJsonObject one{{"letters", words[kind].letters}, {"words", words[kind].words}, {"color", words[kind].color}, {"share", std::round(share * 1e5) / 1e5}};
        if (kind == Sea && stands == looks::Ground::Frozen) {
            one["phase"] = "solid";
            one["words"] = "frozen sea";
            one["color"] = "#baddeb";
        }
        if (kind != Sea) one["warmth"] = words[kind].warmth;
        classes << one;
    }
    // The coasts are those of the nearest share of sea for which there is a file, so they can differ a little from Ray's.
    if (generated) {
        out["heightRangeM"] = QJsonArray{low, peak};
        if (classes.size() <= 1) {
            const QString climate = known && !classes.isEmpty()
                ? "Climate across the body is " + classes.at(0).toObject()["words"].toString() + "."
                : "No climate is known: " + QString::fromStdString(c.outside) + ".";
            const auto layer = reliefLayer(generated->metadata, elevations, low, peak, climate);
            if (!layer.isEmpty()) out["relief"] = layer;
        }
        const QString range = QString("Estimated relief spans %1 to %2 m relative to the reference sphere.").arg(qRound64(low)).arg(qRound64(peak));
        says << range;
        reasons << range;
    } else if (mode == Heights) says << "Using the supplied height grid.";
    else if (allSea) reasons << "Complete sea coverage leaves no coastline.";
    else if (!drawn) says << "Heights: Ray's own planet, without a sea.";
    else if (drawn == shown) says << QString("Heights and coasts: Ray's own planet, %1 % sea.").arg(shown);
    else says << QString("Heights and coasts: Ray's own planet with %1 % sea. Ray draws %2 %.").arg(shown).arg(drawn), reasons << QString("There are maps for some shares of sea only, and that of %1 % is the nearest. Ray's coasts lie a little beside these.").arg(shown);
    if (stands == looks::Ground::Frozen) says << "The sea is frozen.";
    if (known) says << "Warmth: the climate of " + id + "." << "No rain is known.";
    else says << "No climate is known: " + QString::fromStdString(c.outside) + ".";
    // Over a year a pole and the equator get the same light at a tilt of 54 degrees. 102 is as 78, with north below.
    if (const double tilt = climate::printedValue(body, "tilt").toDouble(); known && std::min(tilt, 180 - tilt) > 54) {
        says << "Tilt " + QString::number(tilt, 'f', 0) + ": over the year the poles get more light than the equator.";
        reasons << "The axis leans by " + QString::number(tilt, 'f', 0) + " degrees" + (tilt > 90 ? ", which counts as " + QString::number(180 - tilt, 'f', 0) : QString()) + ". From about 54 on, the poles get more light over the year than the equator.";
    }
    out["reasons"] = reasons;
    out["classes"] = classes;
    return print(known);
}
} // namespace

int main(int count, char** argument) {
    try {
        return run(count, argument);
    } catch (const std::exception& e) {
        return std::fprintf(stderr, "%s\n", e.what()), 1;
    }
}
