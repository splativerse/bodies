#include "looks.h"
#include "debris.h"
#include "air.h"
#include "attachments.h"
#include "ground.h"
#include "shares.h"
#include "sky.h"
#include "../climate/printed.h"
#include "../climate/table.h"
#include "../neighborhood/neighborhood.h"
#include "../system/glow.h"
#include "../system/physics.h"
#include "../system/printed_standpoint.h"
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
QJsonObject find(const QJsonArray& bodies, const QString& id) {
    for (const auto& b : bodies) if (b.toObject()["id"] == id) return b.toObject();
    return {};
}
QJsonValue value(const QJsonObject& body, const char* name) { return body[name].toObject()["value"]; }
QString number(double x) { return QString::number(x, 'g', 4); }
QString percentOf(double share) { return (share < .095 ? QString::number(100 * share, 'g', 2) : QString::number(100 * share, 'f', 0)) + " %"; } // 100 with two digits would be 1e+02

// A moon has the orbit of its planet.
QJsonObject around(QJsonObject body, const QJsonArray& bodies) {
    while (body["kind"].toString() == "moon") body = find(bodies, body["parent"].toString());
    return body;
}

// A scene counts from its start, a valley of Ray's planet, where y points up and z to
// the south. This is the way there and back from the middle of the planet.
constexpr double degree = places::pi / 180;
struct Frame {
    places::Vec east, up, south;
    double radius;
    explicit Frame(const places::Vec& start, double radiusM = surface::terrainRadiusM)
        : east(places::unit(places::cross({0, 1, 0}, start))), up(places::unit(start)), south(places::cross(east, up)), radius(radiusM) {}
    places::Vec of(const places::Vec& v) const { using places::dot; return {dot(v, east), dot(v, up), dot(v, south)}; }
    places::Vec back(const places::Vec& v) const { using places::operator+, places::operator*; return east * v[0] + up * v[1] + south * v[2]; }
    places::Vec fromMiddle(const places::Vec& scene) const { return back({scene[0], scene[1] + radius, scene[2]}); }
    places::Vec inScene(const places::Vec& middle) const { const auto v = of(middle); return {v[0], v[1] - radius, v[2]}; }
};
// Where continents.scene starts, by Planet::home() for seed 1 with plates and its usual sea,
// and where a planet without a sea does, which is the same for all of them.
const Frame coasts({0.40937784221710832, 0.48944256043099349, 0.76997127371118057}), mountains({-803315, 4401634, 4535646});
sky::Spot spotOf(const places::Vec& middle) { const auto u = places::unit(middle); return {std::asin(u[1]), std::atan2(u[0], u[2])}; }

QString plain(double x, int digits) { return QString::number(x, 'f', digits); } // a scene knows no exponents
QString three(const places::Vec& v, int digits) { return plain(v[0], digits) + " " + plain(v[1], digits) + " " + plain(v[2], digits); }
// From a place, toward a direction, both along the axes of the planet.
QString viewpoint(const Frame& frame, const QString& name, const places::Vec& eye, const places::Vec& toward, double half, const QString& key, double ahead = 1000) {
    using places::operator+, places::operator*;
    return "(viewpoint " + name + " (at " + three(frame.inScene(eye), 2) + ") (target " + three(frame.inScene(eye + toward * ahead), 2) + ") (focal-length " + number(12 / std::tan(half)) + ") (key " + key + "))";
}
places::Vec turned(const places::Vec& v, double east) { // around the axis of the planet
    const double c = std::cos(east), s = std::sin(east);
    return {c * v[0] + s * v[2], v[1], c * v[2] - s * v[0]};
}

// The light of the sky has one number in a scene and no color, and Ray counts it from the sun at the start of the scene. While
// the sun is low there, that number gives a sky much too blue or a forest much too dark elsewhere. So the hour goes to the
// nearest one at which the sun has set at the start or stands higher, and not much lower at the place. A Ray that takes the
// sun along the axes of the planet needs none of this.
double clearOf(const sky::Sky& made, double noon, const sky::Spot& at, const Frame& frame) {
    const auto first = spotOf(frame.up);
    const auto height = [&](const sky::Spot& of, double n) { return sky::seen(sky::turned(made, n).sun, of).height; };
    const double wished = height(at, noon);
    for (int k = 0; k <= 360; ++k)
        for (const double n : {noon - k * .25 * degree, noon + k * .25 * degree}) // later first, when the sun is higher
            if (const double is = height(first, n); (is < .9 * degree || is > 15 * degree) && height(at, n) > wished - 3 * degree) return n;
    return noon;
}
constexpr double orbitHeight = 5e6; // as in that scene

// Recover the point under the original orbit reticle on the template sphere.
// Keeping the old look direction would miss the ground on smaller worlds.
places::Vec orbitTarget(const places::Vec& eye, const places::Vec& target, double radius) {
    using namespace places;
    const auto direction = unit(target - eye);
    const double along = -dot(eye, direction);
    const double discriminant = along*along - dot(eye,eye) + coasts.radius*coasts.radius;
    if (along <= 0 || discriminant < 0) return {};
    return unit(eye + direction * (along - std::sqrt(discriminant))) * radius;
}

// The metric surface contract accepts only the plain landscape template.
// Extra forms can install fixed geometry, clearings or local lakes.
bool plainLandscape(const QString& text) {
    static const QRegularExpression extra(R"re(^\s*\((?!planet\s|sun\s|camera\s|viewpoint\s|include "plants\.inc"\)))re",
                                           QRegularExpression::MultilineOption);
    return !extra.match(text).hasMatch();
}

// The degrees by which a body is turned around its axis, so that longitude 0 lies in this
// direction. Ray takes the shortest turn from y to the axis first, and z goes along.
places::Vec zeroOf(const places::Vec& a) {
    return a[1] < -1 + 1e-12 ? places::Vec{0, 0, -1} : places::Vec{-a[0] * a[2] / (1 + a[1]), -a[2], 1 - a[2] * a[2] / (1 + a[1])};
}
double turnOf(const places::Vec& a, const places::Vec& front) {
    const auto zero = zeroOf(a);
    return std::atan2(places::dot(front, places::cross(a, zero)), places::dot(front, zero)) / degree;
}

// Body X, Y, Z expressed in picture-world coordinates. Project the
// meridian back onto the equator even at a nearly inverted pole.
std::array<places::Vec,3> globeAxes(const places::Vec& axis, double turnDeg) {
    using namespace places;
    const auto pole = unit(axis), zero = zeroOf(pole);
    const auto angle = turnDeg * degree;
    const auto front = zero*std::cos(angle) + cross(pole,zero)*std::sin(angle);
    const auto east = unit(cross(pole,front));
    return {east, pole, cross(east,pole)};
}

// Convert the picture axes into the geographic axes of the rendered
// globe. Locked moons have a turn relative to the default meridian.
QJsonArray globeLights(const QJsonArray& bodies, const QString& id, const sky::Sky& picture, const sky::Snapshot* snapshot) {
    using namespace places;
    for (const auto& o : picture.others) {
        if (o.id != id) continue;
        const auto axes = globeAxes(o.axis, length(o.front) > 0 ? turnOf(o.axis,o.front) : 0.);
        sky::Sky geographic{};
        for (size_t i=0; i<3; ++i) {
            const auto& a = picture.axes[i];
            geographic.axes[i] = {dot(a,axes[0]),dot(a,axes[1]),dot(a,axes[2])};
        }
        return sky::illumination(bodies,id,geographic,snapshot);
    }
    return {};
}

// Keep the original request alongside the scene that Ray can actually draw.
// The graph still holds the generating properties at the same id.
struct Render {
    QJsonObject records;
    QStringList notices;
    QString picture(const looks::Wish& wish, const QString& id, int width, bool ring, bool classified = true) {
        if (!width) return {}; // intentional distance simplification
        const auto make = [&]() -> looks::Map {
            if (!classified) return {{}, "missing body class"};
            if (ring && !wish.rings) return {{}, "unsupported rings"};
            if (!ring && !wish.pictures) return {{}, "unsupported picture"};
            if (!wish.map) return {{}, "no map provider"};
            return wish.map(id,width);
        };
        const auto map = make();
        const QString requested = ring ? "ring strip" : "map";
        const QString actual = !map.file.isEmpty() ? requested : ring ? "omitted" : "sphere";
        QJsonObject record = map.metadata;
        record["requested"] = requested;
        record["width"] = width;
        record["actual"] = actual;
        if (map.file.isEmpty()) {
            const QString why = map.reason.isEmpty() ? "no map returned" : map.reason;
            record["reason"] = why;
            notices << (ring ? id + " omitted (" : id + " shown as a plain sphere (") + why + ").";
        } else record["picture"] = QFileInfo(map.file).fileName();
        records[id] = record;
        return map.file;
    }
};

// The camera reports its world position even if the scene file specifies a
// tangent-frame starting view. Use the quantized distant sphere in that same
// world, never the orbit in AU or the camera's temporary tangent frame.
QJsonObject focusFrame(const looks::Wish& wish, const sky::Sky& scene, const sky::Other& sphere, double metres) {
    using namespace places;
    const double radius = plain(sphere.radius,0).toDouble(), scale = plain(metres,12).toDouble();
    const double turn = plain(turnOf(sphere.axis,sphere.front),4).toDouble();
    if (!wish.space || !wish.epoch || !wish.snapshot || !wish.snapshot->axes.contains(sphere.id) ||
        !std::isfinite(wish.snapshot->seconds) || !(radius >= 1 && radius <= 1e13) ||
        !(scale >= 1e-12 && scale <= 1e12) || !std::isfinite(turn) ||
        !(std::abs(length(sphere.axis)-1) < 1e-8 && std::abs(length(sphere.front)-1) < 1e-8 &&
          std::abs(dot(sphere.axis,sphere.front)) < 1e-8)) return {};
    Vec axis;
    QJsonArray center, light;
    for (int i=0; i<3; ++i) {
        if (!(std::abs(sphere.at[i]) <= 1e16)) return {};
        center.append(plain(sphere.at[i],0).toDouble());
        axis[i] = plain(sphere.axis[i],9).toDouble();
        light.append(plain(sphere.sun[i],9).toDouble());
    }
    const auto vector = [](const Vec& v) { return QJsonArray{v[0],v[1],v[2]}; };
    QJsonArray basis;
    for (const auto& v : globeAxes(axis,turn)) basis.append(vector(v));
    QJsonObject result{{"id",sphere.id}, {"epochSeconds",wish.snapshot->seconds}, {"center",center},
            {"axes",basis}, {"metresPerUnit",scale}, {"axis",vector(axis)},
            {"turnDeg",turn}, {"radius",radius}};
    // Keep the physical centre separate from the rounded, scaled Ray
    // centre. The catalogue axes already include the globe composition.
    if (scene.focusOriginM) {
        QJsonArray columns;
        for (const auto& v : scene.axes) columns.append(vector(v));
        const auto id = wish.snapshot->primaryRelative ? "primary" : "system";
        result["reference"] = QJsonObject{{"id",id},{"originM",vector(*scene.focusOriginM)},{"axes",columns}};
    }
    // A fresh globe view can use different world axes. Its direct light
    // has to travel in the same coordinates as its pole and meridian.
    if (wish.focusPreview) {
        result["lightTowardWorld"] = light;
        result["lightStrength"] = plain(sphere.light,9).toDouble();
    }
    return result;
}

// Use the scene's exact world units and decimal precision. No pictures
// or ring strips are requested while sampling changing sphere fields.
QJsonArray spherePreview(const sky::Sky& now, bool guides) {
    const auto xyz = [](const places::Vec& v, int digits) {
        QJsonArray a;
        for (double x : v) a.append(plain(x,digits).toDouble());
        return a;
    };
    QJsonArray spheres;
    for (const auto& o : now.others) {
        QJsonObject sphere{{"id",o.id},{"radius",plain(o.radius,0).toDouble()},
                           {"center",xyz(o.at,0)},{"axis",xyz(o.axis,9)},
                           {"turnDeg",places::length(o.front) > 0 ? plain(turnOf(o.axis,o.front),4).toDouble() : 0.},
                           {"lightTowardWorld",xyz(o.sun,9)},{"lightStrength",plain(o.light,9).toDouble()}};
        if (guides && o.track) {
            const auto& t = *o.track;
            sphere["track"] = QJsonObject{{"center",xyz(t.center,4)},{"u",xyz(t.u,4)},{"v",xyz(t.v,4)}};
        }
        spheres.append(sphere);
    }
    return spheres;
}

// What stands in the sky, in the words of Ray. `eye` is where one looks from.
QString inSky(const sky::Sky& now, const looks::Wish& wish, Render& render, double nearer,
              const places::Vec& eye = {}, const QString& focus = {}, double metres = 1) {
    // From a third of a degree on a body is some pixels wide, and has a face. The map
    // gets about as many pixels as Ray draws of the ball, in a window of usual size.
    const auto wideOf = [](double angle) { return angle < .3 * degree ? 0 : angle < 5 * degree ? 512 : 2048; };
    QString text;
    for (const auto& o : now.others) {
        const double far = places::length(places::operator-(o.at, eye));
        const auto map = render.picture(wish, o.id, wideOf(2 * o.radius / far), false, o.classified);
        const auto radius = plain(o.radius,0);
        text += "(distant \"" + o.id + "\" (at " + three(o.at, 0) + ") (r " + radius + ") (axis " + three(o.axis, 9) + ")";
        const auto turn = places::length(o.front) > 0 ? plain(turnOf(o.axis, o.front), 4) : QString{};
        if (!turn.isEmpty()) text += " (turn " + turn + ")";
        if (wish.guides && o.id == focus) {
            const auto scale = plain(metres,12);
            text += " (focus " + scale + ")";
            auto record = render.records.value(o.id).toObject();
            QJsonArray axis;
            for (const auto component : o.axis) axis.append(plain(component,9).toDouble());
            record["axis"] = axis;
            record["turnDeg"] = turn.toDouble();
            record["radius"] = radius.toDouble();
            record["metresPerUnit"] = scale.toDouble();
            const auto frame = turn.isEmpty() ? QJsonObject{} : focusFrame(wish,now,o,metres);
            if (!frame.isEmpty()) record["focusFrame"] = frame;
            if (render.records.contains(o.id)) render.records[o.id] = record;
        }
        if (wish.guides && o.track) {
            const auto& t = *o.track;
            text += "\n  (track (center " + three(t.center, 4) + ") (u " + three(t.u, 4) + ") (v " + three(t.v, 4) + "))";
        }
        // A map holds the whole color.
        text += map.isEmpty() ? " (color " + three(o.color, 5) + ")" : " (picture \"" + map + "\")";
        if (wish.layers && o.id == focus && wish.place != "moons") {
            auto record = render.records.value(o.id).toObject();
            text += wish.layers(radius.toDouble() * metres, record, render.notices);
            if (!record.isEmpty()) render.records[o.id] = record;
        }
        text += "\n  (light (toward " + three(o.sun, 9) + ") (strength " + plain(o.light, 9) + "))";
        // Ray takes one ring for a body, so of several it is the broadest.
        const sky::Ring* broad = nullptr;
        for (const auto& r : now.rings)
            if (r.about == o.id && r.inner >= o.radius && r.outer + nearer < far && (!broad || r.outer - r.inner > broad->outer - broad->inner)) broad = &r;
        for (const auto& r : now.rings) {
            if (r.about != o.id || &r == broad || !wideOf(2 * r.outer / far)) continue;
            const QString reason = r.inner < o.radius || r.outer + nearer >= far ? "ring outside supported bounds" : "one ring per body";
            render.records[r.id] = QJsonObject{{"requested","ring strip"},{"actual","omitted"},{"reason",reason}};
            render.notices << r.id + " omitted (" + reason + ").";
        }
        if (broad)
            if (const auto strip = render.picture(wish, broad->id, wideOf(2 * broad->outer / far), true); !strip.isEmpty())
                text += "\n  (rings (inner " + plain(broad->inner, 0) + ") (outer " + plain(broad->outer, 0) + ") (picture \"" + strip + "\"))";
        text += ")\n";
    }
    return text;
}

// The stars around, along the axes of the body one stands on.
QString starsOf(const sky::Sky& now, const QJsonObject& host) {
    const auto frame = host["neighborhood"].toObject();
    auto sky = neighborhood::of(std::uint64_t(frame.value("seed").toDouble(host["seed"].toDouble())));
    if (!frame.isEmpty() && !neighborhood::centerOn(sky,frame["host"].toString().toStdString(),
            frame["homeTemperature"].toDouble(),frame["homeLight"].toDouble())) {
        qWarning("Cannot place the requested star in its neighborhood");
        return {};
    }
    QString text = "# x y z, lux, red green blue. Made up from the seed (neighborhood)\n";
    for (const auto& s : sky.stars) {
        if (s.magnitude > neighborhood::visible) continue;
        using places::operator+, places::operator*;
        const auto v = now.axes[0] * s.toward[0] + now.axes[1] * s.toward[1] + now.axes[2] * s.toward[2];
        const auto c = glow(s.temperature);
        text += QString::asprintf("%.6f %.6f %.6f  %.4g  %.3f %.3f %.3f\n", v[0], v[1], v[2], neighborhood::lux(s.magnitude), c[0], c[1], c[2]);
    }
    return text;
}

// The camera stays in the same local numerical range at any physical scale.
// A renderer without the ground switch still has its planet behind the camera.
struct Space { sky::Sky now; places::Vec eye, toward; double farther; }; // farther: a true meter against one of the scene
constexpr double spaceDistance = 1e7;
constexpr double spaceHalf = 31 * degree; // of a lens of 20 mm
std::optional<Space> space(const QJsonArray& bodies, const QString& id, bool family, const sky::Snapshot* snapshot) {
    using places::operator+, places::operator*;
    // Ray takes places of a camera up to 100,000 km and flies about 1,200 km in a second out there.
    // So its middle is 8 seconds away and the way around it takes 50, whatever its size.
    constexpr double height = 9e7, up = 50 * degree;
    auto made = sky::before(bodies, id, spaceDistance, family, snapshot);
    if (!made) return {};
    Space out{std::move(made->sky), coasts.fromMiddle({0, height, 0}), {}, 1 / made->grown};
    // The picture has no horizon, but Ray holds its upper edge to the y of the scene.
    const auto right = coasts.back({1, 0, 0}), top = coasts.back({0, std::cos(up), std::sin(up)}), back = places::cross(right, top);
    const auto turn = [&](places::Vec& v) { v = right * v[0] + top * v[1] + back * v[2]; };
    turn(out.now.sun);
    for (auto& v : out.now.axes) turn(v);
    for (auto& o : out.now.others) {
        turn(o.at), turn(o.axis), turn(o.sun), turn(o.front), o.at = out.eye + o.at;
        if (o.track) {
            turn(o.track->center), turn(o.track->u), turn(o.track->v);
            o.track->center = out.eye + o.track->center;
        }
    }
    out.toward = back * -1;
    return out;
}

constexpr double sunRadius = 109.1, sunKelvin = 5772; // radius in those of the Earth
constexpr double dimmest = .02, brightest = 4, widest = 5; // what a picture can still show, by eye
constexpr double dimmestInSpace = .5, brightestInSpace = 1.5; // where nothing else is lit, a camera sets itself to the one body
// The light of the star at a body, and how a picture can show it.
struct Light {
    bool known = false;
    looks::Sun seen{};
    double strength = 0, size = 0; // against those of the Sun at the Earth
    QStringList said() const {
        if (strength > seen.strength) return {"The light is drawn stronger than it is, or the picture would be black."};
        if (strength < seen.strength) return {"The light is drawn weaker than it is, or the picture would be white."};
        return {};
    }
};
Light lightOf(const QJsonObject& star, double far, double light, bool inSpace) {
    const double kelvin = value(star, "temperature").toDouble(), radius = value(star, "radius").toDouble();
    if (!(kelvin > 0 && radius > 0 && far > 0 && light > 0)) return {};
    const auto seen = looks::sun(kelvin, light);
    return {true, seen, std::clamp(seen.strength, inSpace ? dimmestInSpace : dimmest, inSpace ? brightestInSpace : brightest), radius / sunRadius / far};
}
bool stellarOptics(const QJsonObject& star) {
    const auto valid = [&](const char* key, const char* unit) {
        const auto row = star[key].toObject();
        const double x = row["value"].toDouble();
        return row["unit"] == unit && std::isfinite(x) && x > 0;
    };
    return valid("temperature","K") && valid("radius","earth") && valid("luminosity","sun");
}
// The sun of continents.scene is the Sun at the Earth, low and a little warm. This makes it
// the star, which stands `toward` there, along the axes of the planet.
const char* const noSun = "The sun in continents.scene is written in another way than looks knows.";
struct SunBinding {
    air::Light reference;
    QJsonArray color;
    double intensity;
    QJsonObject preview;
};
bool putSun(QString& text, const Frame& frame, const places::Vec& toward, const Light& light, bool free,
            SunBinding* binding = nullptr) {
    static const QRegularExpression form(R"(\(sun \(azimuth (\S+)\) \(elevation (\S+)\) \(color (\S+) (\S+) (\S+)\) \(intensity (\S+)\) \(ambient (\S+)\) \(radius (\S+)\) \(haze (\S+)\)\))");
    const auto m = form.match(text);
    if (!m.hasMatch()) return false;
    bool validTemplate = true;
    const auto today = [&](int i) {
        bool ok;
        const double value = m.captured(i).toDouble(&ok);
        validTemplate &= ok && std::isfinite(value);
        return value;
    };
    const auto sun = frame.of(toward);
    // `ambient` is the light that the sky throws on clouds, ground and leaves. Ray
    // does not take it from the sun, so it has to follow here. With the 0.34 of
    // the Earth a distant moon had bright clouds before a dark brown sky.
    // A Ray that takes the way to the sun along the axes of the planet counts these numbers for a sun 30 degrees high, about as
    // in that scene. An older one counts them for the ground at the start, where the sun has another height at each hour. So
    // they have to change with it, or the star would not stay the same.
    air::Given given{{today(3) * light.seen.red, today(4) * light.seen.green, today(5) * light.seen.blue}, today(7) * light.strength};
    if (!free) given = air::atStart(given, std::sin(today(2) * degree), sun[1]);
    // Use the very same rounded values for both the scene and its preview.
    const QStringList direction{plain(toward[0],9), plain(toward[1],9), plain(toward[2],9)};
    const QStringList rgb{number(given.color[0]), number(given.color[1]), number(given.color[2])};
    const auto intensity = number(today(6) * light.strength), ambient = number(given.sky);
    const auto radius = number(today(8) * std::min(light.size, widest / today(8)));
    if (binding) {
        *binding = {{today(3), today(4), today(5)}, {rgb[0].toDouble(), rgb[1].toDouble(), rgb[2].toDouble()},
                    intensity.toDouble(), {}};
        const auto positive = [](double v) { return std::isfinite(v) && v > 0; };
        const auto nonnegative = [](double v) { return std::isfinite(v) && v >= 0; };
        if (free && validTemplate && positive(light.seen.strength) && positive(places::length(toward)) &&
            std::all_of(given.color.begin(), given.color.end(), nonnegative) &&
            positive(binding->intensity) && nonnegative(given.sky) && positive(radius.toDouble())) {
            binding->preview = {{"towardWorld", QJsonArray{direction[0].toDouble(), direction[1].toDouble(), direction[2].toDouble()}},
                                {"color", binding->color}, {"intensity", binding->intensity},
                                {"ambient", ambient.toDouble()}, {"radiusDeg", radius.toDouble()}};
        }
    }
    text.replace(m.captured(0), "(sun " + (free ? "(toward " + direction.join(' ') + ")" : "(azimuth " + plain(std::atan2(sun[0], sun[2]) / degree, 4) + ") (elevation " + plain(std::asin(std::clamp(sun[1], -1., 1.)) / degree, 4) + ")")
        + " (color " + rgb.join(' ') + ") (intensity " + intensity + ") (ambient " + ambient
        + ") (radius " + radius + ") (haze " + m.captured(9) + "))");
    return true;
}

// Keep the primary's display gain (including any clamp) common to both
// stars. Clamping a faint companion independently would brighten it to
// the primary's level in a distant system.
QJsonArray localLights(const QJsonArray& bodies, const QJsonObject& host, const QJsonObject& primary,
                       const QJsonArray& lights, const looks::Wish& wish, bool plainMapped,
                       const SunBinding& bound, const Light& light, QString& text, QStringList& said) {
    QJsonArray expected;
    if (lights.size() < 2 || (wish.names && (!wish.pairPreview || wish.summary))) return expected;
    const auto skip = [&](const QString& reason) {
        said << "This scene binds only the primary star. " + reason;
        return expected;
    };
    if (!wish.snapshot) return skip("The second light requires a paused epoch.");
    if (!wish.toward) return skip("The renderer lacks planet-relative sunlight.");
    const auto first = lights.first().toObject();
    if (first["id"] != primary["id"]) return skip("The primary frame could not be confirmed.");
    expected.append(QJsonObject{{"slot",0},{"id",first["id"]},{"color",bound.color},{"intensity",bound.intensity},
        {"towardWorld",first["toward"]},{"shadow","primary"},{"enabled",bound.intensity >= .001}});
    if (!wish.directionalCheck)
        return skip("The renderer lacks the full directional, epoch or bare height-map contract.");
    if (lights.size() != 2) return skip("Only one additional source is supported.");
    // Quick clock samples cannot prove a height map is installed. The
    // consumer must already have the matching pair in a full scene.
    if (!wish.names && !plainMapped) return skip("The second light requires a bare height map without placed geometry.");
    const auto other = lights[1].toObject();
    const auto reason = wish.directionalCheck(host, primary, find(bodies,other["id"].toString()));
    if (!reason.isEmpty()) return skip(reason);
    const auto flux = other["irradianceWm2"].toDouble();
    if (!(flux > 0 && light.seen.strength > 0)) return skip("The pair needs two resolved irradiances.");
    const auto seen = looks::sun(other["temperatureK"].toDouble(), flux / stars::physics::solarFlux);
    const auto intensity = bound.intensity * (seen.strength / light.seen.strength);
    if (!(intensity >= std::numeric_limits<float>::min() && intensity <= 1000))
        return skip("The secondary intensity is outside the renderer's range.");
    const QJsonArray color{bound.reference[0]*seen.red, bound.reference[1]*seen.green, bound.reference[2]*seen.blue};
    for (const auto channel : color)
        if (!(channel.isDouble() && channel.toDouble() <= 1 &&
              (channel.toDouble() == 0 || channel.toDouble() >= std::numeric_limits<float>::min())))
            return skip("The secondary color is outside the renderer's range.");
    const auto decimal = [](double v) { return QString::number(v, 'f', QLocale::FloatingPointShortest); };
    const auto rgb = [&](const QJsonArray& v) { return decimal(v[0].toDouble()) + " " + decimal(v[1].toDouble()) + " " + decimal(v[2].toDouble()); };
    if (!wish.names)
        text += QString("\n(directional (toward %1) (color %2) (intensity %3) (shadow on))\n")
            .arg(rgb(other["toward"].toArray()), rgb(color), decimal(intensity));
    expected.append(QJsonObject{{"slot",1},{"id",other["id"]},{"color",color},{"intensity",intensity},
        {"towardWorld",other["toward"]},{"shadow","local-hard"},{"enabled",true}});
    said << "The second star adds direct light and local hard shadows. Climate and thermal heating use only the primary star.";
    return expected;
}
}

// Red, green and blue at 612, 549 and 465 nm after Planck, each against the Sun.
// `light` counts all wavelengths. A cool star sends more of it as infrared, so
// less than that share can be seen.
looks::Sun looks::sun(double kelvin, double light) {
    const auto against = [&](double nm) {
        const double c = 1.4388e7 / nm;
        return std::expm1(c / sunKelvin) / std::expm1(c / kelvin) / std::pow(kelvin / sunKelvin, 4);
    };
    const double r = against(612), g = against(549), b = against(465), most = std::max({r, g, b});
    return {r / most, g / most, b / most, light * most};
}

// Use the globe framing calculation without drawing a map or writing a
// scene. A family can have a different scale. The session compares the
// entire initial binding before applying a preview to the loaded sphere.
QJsonObject looks::previewFocus(const QJsonArray& bodies, const QString& id, const Wish& wish, double* radiusM) {
    if (const auto out = space(bodies,id,false,wish.snapshot))
        for (const auto& sphere : out->now.others)
            if (sphere.id == id && places::length(sphere.front) > 0) {
                const auto frame = focusFrame(wish,out->now,sphere,out->farther);
                // Match inSky's radius check before rounding metresPerUnit.
                if (radiusM) *radiusM = frame["radius"].toDouble() * out->farther;
                return frame;
            }
    return {};
}

// Distant centres use world axes, while camera and viewpoint use the
// tangent frame. A canonical frame starts at zero latitude and longitude.
places::Vec looks::canonicalCamera(const places::Vec& world) {
    return Frame({0,0,1}).inScene(world);
}

QString looks::orbitSun(const QJsonObject& star, const places::Vec& relativeM) {
    // Orbital sampling only requires mass. Check optical data when binding the lamp.
    if (!stellarOptics(star)) return {};
    const double distance = places::length(relativeM) / stars::physics::au;
    if (!(distance > 0 && std::isfinite(distance))) return {};
    const double flux = value(star,"luminosity").toDouble()/(distance*distance);
    if (!std::isfinite(flux)) return {};
    const auto light = lightOf(star,distance,flux,true);
    if (!light.known) return {};
    const auto& s = light.seen;
    return "(sun (toward " + three(places::operator*(places::unit(relativeM),-1.),9) + ") (color "
        + number(s.red) + " " + number(s.green) + " " + number(s.blue) + ") (intensity "
        + number(3.6*light.strength) + ") (ambient " + number(.34*light.strength)
        + ") (radius " + number(std::min(.27*light.size,widest)) + "))";
}

QString looks::snow(const QJsonArray& bodies, const QString& id) {
    const auto all = climate::latitudeClimate(bodies, find(bodies, id));
    return all.outside.empty() ? QString::fromStdString(climate::snowTable(all)) : QString();
}

QStringList looks::places(const QString& text) {
    static const QRegularExpression form(R"re(^\s*\(viewpoint\s+([^\s()"]+))re", QRegularExpression::MultilineOption);
    QStringList names;
    for (auto all = form.globalMatch(text); all.hasNext();) names << all.next().captured(1);
    return names << "home";
}

looks::Scene looks::scene(const QJsonArray& bodies, const QString& id, const QString& scenes, const Wish& wish) {
    const auto body = find(bodies, id);
    if (body.isEmpty()) return {{}, {}, {}, {}, {}, "There is no " + id + "."};
    const auto kind = body["kind"].toString(), cls = value(body, "class").toString();
    if (kind != "planet" && kind != "moon") return {{}, {}, {}, {}, {}, id + " is a " + kind + ". Ray has no ground for it."};
    // One without ground shows from space, if this Ray can draw a body there.
    const auto profile = stars::standpoint::fromPrinted(body);
    const bool envelope = profile.name && std::string_view(profile.name) == "envelope";
    const bool floats = envelope || (!body.contains("ground") && (cls == "giant" || cls == "hulled"));
    const auto what = id + (cls == "giant" ? " is a giant" : " has a hydrogen envelope");
    if (floats && !wish.sky) return {{}, {}, {}, {}, {}, what + ". This Ray draws only bodies with ground."};
    if (floats && wish.at) return {{}, {}, {}, {}, {}, what + ", so it has no ground to stand on."};

    const bool family = wish.space && wish.guides && wish.place == "moons" && !wish.at;
    // Respect an explicit unknown reference even when a rock class is present.
    const bool unknown = !floats && (cls.isEmpty() || !stars::standpoint::hasGround(profile));
    if (unknown && (!wish.sky || wish.at))
        return {{}, {}, {}, {}, {}, id + " has no known surface. It needs a renderer with a space view."};
    const bool globe = (wish.space && wish.place == "globe" && !wish.at) || unknown;
    const auto round = around(body, bodies);
    const auto star = find(bodies, round["parent"].toString());
    const bool fromSpace = floats || globe || family;
    // An unresolved profile still has authority over the stock landscape.
    // A local clearing on an old renderer cannot exclude distant stands.
    const bool profiled = body.contains("biosphere-key") || body.contains("biosphere");
    const auto occupancy = value(body, "biosphere").toString();
    const bool excludePlants = wish.suppressVegetation || (profiled && occupancy != "established");
    if (excludePlants && !(fromSpace ? wish.space : wish.bare))
        return {{}, {}, {}, {}, {}, "This renderer cannot exclude preview vegetation for " + id + "."};
    auto light = lightOf(star, value(round, "orbit").toDouble(), value(body, "light").toDouble(), fromSpace);
    if (wish.snapshot) {
        const auto incident = sky::radiation(bodies,id,star,*wish.snapshot);
        light = lightOf(star, incident.distanceAu, incident.lightEarth, fromSpace);
        light.size = incident.angularRadiusDeg / .27;
    }
    if (!light.known) return {{}, {}, {}, {}, {}, "Nothing says how much light reaches " + id + "."};

    QFile file(scenes + "/planet/continents.scene");
    if (!file.open(QIODevice::ReadOnly)) return {{}, {}, {}, {}, {}, "Cannot read " + file.fileName() + "."};
    auto text = QString::fromUtf8(file.readAll());
    // Older Ray resource sets supply frame defaults and all meshes together.
    const auto useResources = [&](const QString& optional) {
        const auto folder = scenes + "/planet/";
        const auto name = !optional.isEmpty() && QFile::exists(folder + optional) ? optional : "plants.inc";
        text.replace("\"plants.inc\"", "\"" + folder + name + "\"");
    };
    Render render;
    if (fromSpace) {
        useResources(wish.space ? "frame.inc" : "");
        const auto out = space(bodies, id, family, wish.snapshot);
        if (!out && family) return {{}, {}, {}, {}, {}, "No moon system can be drawn for " + id + "."};
        if (!out) return {{}, {}, {}, {}, {}, "Nothing says where " + id + " stands."};
        // The camera starts there too, so that nothing leads down to the stand-in.
        static const QRegularExpression views(R"(\((camera|viewpoint) .*\)\n?)");
        text.remove(views);
        if (wish.space) {
            static const QRegularExpression planetForm(R"(^\s*\(planet\s+)", QRegularExpression::MultilineOption);
            const auto start = planetForm.match(text);
            if (!start.hasMatch()) return {{}, {}, {}, {}, {}, "Missing planet form in continents.scene."};
            text.insert(start.capturedEnd(), "(ground off) ");
        }
        const QString name = family ? "moons" : globe ? "globe" : "orbit";
        const auto view = viewpoint(coasts, name, out->eye, out->toward, spaceHalf, "o", spaceDistance);
        text += view + "\n" + QString(view).replace("(viewpoint " + name, "(camera").remove(QRegularExpression(R"( \(focal-length .*\)(?=\)$))")) + "\n";
        const auto lights = globeLights(bodies,id,out->now,wish.snapshot);
        if (wish.names) return {text, {}, {}, {}, {}, {}, {}, false, lights};
        text += "; What is there, where the orbits show it.\n" + inSky(out->now, wish, render, 0, out->eye, id, out->farther) + "(far-lights \"" + lightsFile + "\")\n";
        text.replace(QRegularExpression(R"re(\(snow "([^"]+)"\))re"), "(snow \"" + scenes + "/planet/\\1\")");
        if (!putSun(text, coasts, out->now.sun, light, wish.toward)) return {{}, {}, {}, {}, {}, noSun};
        const double from = spaceDistance * out->farther / 1000;
        QStringList said{id + " from space, " + QLocale(QLocale::English, QLocale::UnitedStates).toString(std::round(from / 1000) * 1000, 'f', 0) + " km from its middle. The place is our choice.",
            wish.snapshot ? "The planets and moons use the selected epoch." : "Which way its moons stand is made up, as in the orbits, and so are the stars."};
        if (unknown) said << "No known surface. Showing the body from space.";
        if (!wish.space) said << "Behind you is Ray's own planet, a placeholder in this renderer.";
        else if (!floats && render.records.value(id).toObject()["actual"] == "map") said << "The globe uses a generated map. Local terrain can differ.";
        if (family) said << "Use the maximum HUD for moon labels and orbital paths.";
        if (floats && render.records.value(id).toObject()["actual"] == "map") {
            const auto record = render.records.value(id).toObject();
            if (record.contains("bandFrequency"))
                said << "Visible layer at the bulk radius. The map approximates " + record["approximation"].toString() + ".";
            else said << "The envelope map does not report a physical jet scale.";
        }
        if (lights.size() > 1) said << "This scene binds only the primary star. Additional lighting requires local terrain.";
        said << render.notices << light.said();
        return {text, {}, starsOf(out->now, star), "space around " + id, said, {}, {}, false, lights, render.records};
    }
    // Another coast than in that scene, where few clouds stand before a low sun
    // over the sea, so that its color and strength show at a glance.
    static const QRegularExpression coast(R"(\(viewpoint coast .*\))");
    if (!coast.match(text).hasMatch()) return {{}, {}, {}, {}, {}, "continents.scene has no coast any more."};
    // Generated dry terrain uses the equator at longitude zero as origin.
    const auto ground = groundOf(body);
    // Atmospheric freeze-out and frozen surface water are independent.
    // An unavailable pressure alone cannot establish a vacuum.
    const auto atmosphere = value(body, "air").toString();
    const bool airless = atmosphere == "lost" || atmosphere == "frozen";
    QStringList gasNotes;
    const auto gas = atmosphere == "can stay" && wish.gas ? wish.gas(body, gasNotes) : QString{};
    const auto column = gas.isEmpty() && atmosphere == "can stay" && wish.airColumn ? wish.airColumn(body) : std::nullopt;
    const auto cloud = value(body, "cloud");
    const bool clear = wish.zeroCover && (!cloud.isDouble() || cloud.toDouble() == 0.);
    QString medium = gas;
    if (airless && wish.air) medium = " (air 0)";
    else if (column && *column < 1.) medium = " (air " + QString::number(*column, 'g', 8) + ")";
    const QString weather = !gas.isEmpty() || (airless && wish.air) ? medium :
        medium + (clear ? QString(" (cover 0)") : cloudsOf(body));
    const bool wet = ground == Ground::Sea || ground == Ground::Frozen, open = ground == Ground::Sea || !wish.bare; // open: water, for all that this Ray can do
    surface::HeightMap map;
    if (!wet && !wish.names) {
        if (wish.heightMap) map = wish.heightMap(bodies, body, wish.maps);
        else map.reason = "This renderer does not advertise planet height-map.";
    }
    const bool mapped = !map.file.isEmpty();
    const auto source = map.metadata.value("id").toString();
    QString form, terrain = mapped ? "1-map-" + source : "1";
    std::optional<int> radius;
    bool plainMapped = false;
    double planetRadius = surface::terrainRadiusM;
    QStringList radiusNotes;
    if (mapped) {
        // Ray reserves 3 km of its 9 km elevation budget for local detail.
        // The cached file retains the provider's full signed elevations.
        const auto scale = plain(std::min(1., 6000. / map.metadata["limitM"].toDouble()), 12);
        map.metadata["renderScale"] = scale.toDouble();
        form = " (height-map \"" + map.file + "\" \"" + source + "\" " + scale + ")";
        const auto attached = [&] {
            if (wish.at || wish.place.isEmpty()) return false;
            for (const auto& node : attachments(star["seed"].toInteger(-1), terrain, id))
                if (node.id == wish.place) return true;
            return false;
        };
        plainMapped = plainLandscape(text) && !attached();
        if (!wish.radius) {
            radiusNotes << "The renderer lacks support for a physical radius on this terrain.";
        } else if (!plainMapped) {
            radiusNotes << "A scene with extra geometry uses the original terrain projection.";
        } else {
            radius = wish.radius(body, map, radiusNotes);
        }
        if (radius) {
            planetRadius = *radius;
            form += QString(" (radius %1)").arg(*radius);
            terrain += "-r" + QString::number(*radius);
        }
        if (airless && wish.air && clear) form += " (cover 0)";
        map.metadata["radiusExplicit"] = radius.has_value();
        map.metadata["referenceRadiusM"] = planetRadius;
    }
    auto terrainInfo = map.metadata;
    // A global ocean has no surveyed coast. Never round partial inventory
    // up to a full ocean or invent ice support on a legacy renderer.
    const bool continuous = wet && wish.fullSea && seaFraction(body) == 1. &&
                            (ground != Ground::Frozen || wish.bare);
    if (continuous) {
        // Both quick and full visits must resolve the same placement file.
        // Only the stock plate template has a known equatorial origin and
        // insertion points for the datum, ground and atmospheric controls.
        static const QRegularExpression oceanTemplate(
            R"re(^\(planet \(seed 1\) \(landforms plates\) \(sea 0\.71 water\) \(snow "[^"]+"\)\)$)re",
            QRegularExpression::MultilineOption);
        const auto resolveRadius = ground == Ground::Frozen ? wish.iceRadius : wish.seaRadius;
        if (!resolveRadius) {
            radiusNotes << (ground == Ground::Frozen
                ? "The renderer lacks support for a physical radius on a complete frozen sea."
                : "The renderer lacks support for a physical radius on a complete sea.");
        } else if (!plainLandscape(text) || !oceanTemplate.match(text).hasMatch()) {
            radiusNotes << "A physical sea radius needs the plain plates scene.";
        } else if (const auto requested = resolveRadius(body, !gas.isEmpty(), radiusNotes)) {
            radius = int(std::round(*requested));
            planetRadius = *radius;
            terrainInfo = {{"continuousSea", true}, {"radiusM", *requested},
                           {"radiusExplicit", true}, {"referenceRadiusM", planetRadius}};
        }
    }
    // The legacy terrestrial palette is a preview. A liquid phase alone
    // establishes neither a water cycle nor suitability for vegetation.
    const bool waterCycle = value(body, "water") == "may be liquid" &&
        (!body.contains("sea-of") || value(body, "sea-of") == "water");
    const bool coastalPlants = !continuous && ground == Ground::Sea && waterCycle && !excludePlants;
    const auto plates = surface::plateSea(seaFraction(body), continuous);
    const int percent = plates.percent;
    // Ray's full-sea tangent frame is at the equator on the prime meridian.
    const Share ocean{{0, 0, planetRadius}, 0, 0, 1.2}; // 3 m including eye height
    const auto& own = continuous ? ocean : shareOf(percent);
    const auto frame = wet ? Frame({own.start[0], own.start[1], own.start[2]}, planetRadius) :
                       mapped ? Frame({0, 0, 1}, planetRadius) : mountains;
    using places::operator*;
    // The initial named view clears all mapped relief until Ray probes the
    // actual ground. Only the legacy terrain has a surveyed summit.
    constexpr double approach = 9000.;
    const places::Vec shore = wet ? sky::up({own.latitude * degree, own.longitude * degree}) * (planetRadius + own.height + 1.8) : sky::up({23.6675 * degree, -156.03979 * degree}) * (planetRadius + (mapped ? approach : 2413.9));
    const auto here = spotOf(shore);
    const auto share = plates.share();
    if (wet) {
        terrain = plates.terrain();
        if (radius) terrain += "-r" + QString::number(*radius);
    }
    const QString surface = wet && !continuous ? "coast" : "surface";
    // The orbits tab says over which latitude the sun stands. The hour is chosen: a
    // low sun in the morning, or the night that has most to see.
    constexpr double low = 10.4 * degree;
    const bool dark = wish.sky && wish.place == "night";
    const auto made = sky::of(bodies, id, wish.snapshot, radius ? sky::Projection::Physical : sky::Projection::EarthSize,
                              !wish.summary);
    if (!made) return {{}, {}, {}, {}, {}, "Nothing says where " + id + " stands."};
    // Of any other place the hour follows from the same two heights of the sun.
    constexpr double lowAbove = 31.1 * degree;
    const bool atHome = mapped && wish.place == "home";
    const auto there = wish.at ? sky::Spot{wish.at->latitude * degree, wish.at->longitude * degree} : atHome ? spotOf(frame.up) : here;
    const bool high = wish.at && wish.at->orbit;
    const auto day = wish.snapshot ? *made : sky::turned(*made, wish.toward ? sky::morning(*made, there, high ? lowAbove : low) : clearOf(*made, sky::morning(*made, there, high ? lowAbove : low), there, frame));
    const auto after = !wish.snapshot && wish.sky && (!wish.names || dark) ? sky::turned(*made, sky::night(*made, here)) : day;
    const auto& now = dark ? after : day;
    auto drawn = day; // nobody looks at a planet that Ray does not draw
    if (!wish.sky) drawn.others.clear();
    const auto view = wish.names ? sky::View{{}, 21.8 * degree} : sky::byDay(drawn, here, !wet ? sky::seen(day.sun, here).azimuth : percent == usualSea ? 44.4 * degree : 90 * degree);
    text.replace(coast, viewpoint(frame, surface, shore, sky::toward(view.to, here), view.half, "k"));
    // The orbit is above another coast each time, so that the sun stands as high
    // there as it did in that scene, or as high as it gets.
    static const QRegularExpression orbit(R"(\(viewpoint orbit \(at (\S+) (\S+) (\S+)\) \(target (\S+) (\S+) (\S+)\) \(focal-length 30\) \(key o\)\))");
    double over = 0; // how high the sun stands below the orbit
    if (const auto m = orbit.match(text); m.hasMatch()) {
        const auto at = [&](int i) { return places::Vec{m.captured(i).toDouble(), m.captured(i + 1).toDouble(), m.captured(i + 2).toDouble()}; };
        auto eye = coasts.fromMiddle(at(1)), to = coasts.fromMiddle(at(4));
        if (radius) {
            to = orbitTarget(eye, to, planetRadius);
            eye = places::unit(eye) * (planetRadius + orbitHeight);
        }
        const auto below = spotOf(eye);
        const double noon = sky::morning(*made, below, lowAbove), is = std::atan2(now.sun[0], now.sun[2]);
        const double east = wish.snapshot ? 0. : is - noon;
        over = sky::seen(now.sun, spotOf(turned(eye, east))).height;
        text.replace(m.captured(0), viewpoint(frame, "orbit", turned(eye, east), places::unit(turned(places::operator-(to, eye), east)), 21.8 * degree, "o"));
    }
    const auto night = wish.sky && !wish.names ? sky::byNight(after, here) : view;
    if (wish.sky) {
        text += viewpoint(frame, "night", shore, sky::toward(night.to, here), night.half, "n") + "\n";
        if (!wish.names) text += "; What stands in its sky, where the orbits show it.\n" + inSky(now, wish, render, planetRadius) + "(far-lights \"" + lightsFile + "\")\n";
    }
    std::optional<Stand> stand;
    const bool landing = mapped && (atHome || dark || wish.place == surface || wish.place.isEmpty());
    if (wish.at || landing) {
        // From high above straight down, with north above as on a map.
        // Nobody knows where the sea lies there, so without a planet in the sky it is the sun that one looks at.
        const auto to = high ? sky::View{{-90 * degree, 0}, 21.8 * degree} :
                        dark && !wish.at ? night : sky::byDay(drawn, there, sky::seen(now.sun, there).azimuth);
        stand = Stand{terrain, wish.at ? wish.at->latitude : there.latitude / degree,
                      wish.at ? wish.at->longitude : there.longitude / degree, to.to.azimuth / degree,
                      to.to.height / degree, high ? std::optional(orbitHeight) : std::nullopt};
        // Above all mountains, and never quite straight down, which a scene does not allow.
        text += viewpoint(frame, "there", sky::up(there) * (planetRadius + (high ? orbitHeight : approach)), sky::toward({std::max(to.to.height, -89.9 * degree), to.to.azimuth}, there), to.half, "j") + "\n";
    }
    const auto lights = wish.sky && !wish.names ? starsOf(now, star) : QString();
    QString table;
    const auto c = groundColor(body).value_or(sky::colorOf(body));
    const auto bare = " (bare " + three({c[0], c[1], c[2]}, 4) + ")";
    constexpr const char *white = "snow 2 2 1000\n1 1\n1 1\n", *none = "snow 2 2 1000\n0 0\n0 0\n";
    const auto material = ground == Ground::Sea && wish.seaMaterial ? wish.seaMaterial(body) : std::nullopt;
    QStringList thermalNotes;
    QString facetNote;
    bool bareSurface = false;
    if (wet) {
        if (continuous) {
            static const QRegularExpression home(R"(\(camera .*\))");
            if (!home.match(text).hasMatch()) return {{}, {}, {}, {}, {}, "Missing initial camera in continents.scene."};
            text.replace(home, "(camera (at 0 3 0) (target 0 3 -1000))");
        }
        // A Ray that reads tables of snow has one in this scene, by a name that counts from its folder.
        static const QRegularExpression named(R"re(\(snow "([^"]+)"\))re");
        const auto snowy = named.match(text);
        table = snowy.hasMatch() && !wish.names && (waterCycle || !open) ? snow(bodies, id) : QString();
        if (open && !waterCycle) table = none;
        if (table.isEmpty() && !open) table = white;
        static const QRegularExpression sea(R"(\(sea 0\.71 water\))");
        if (!sea.match(text).hasMatch()) return {{}, {}, {}, {}, {}, "The sea in continents.scene is written in another way than looks knows."};
        if (material) {
            // Only validated numeric values cross into scene instructions.
            text.prepend(QString("(material sea-medium (type liquid) (density %1) (tension %2) (ior %3))\n")
                .arg(material->density, 0, 'g', 15).arg(material->tension, 0, 'g', 15).arg(material->index, 0, 'g', 15));
        }
        // Older templates omit the snow form, our usual insertion point.
        const auto fallback = excludePlants ? medium + bare : medium;
        text.replace(sea, "(sea " + share + (material ? " sea-medium)" : " water)") + (!snowy.hasMatch() ? fallback : QString()));
        bareSurface = !coastalPlants && (wish.bare || radius.has_value());
        if (snowy.hasMatch()) {
            const auto file = table.isEmpty() ? scenes + "/planet/" + snowy.captured(1) : snowFile;
            auto land = bareSurface ? bare : QString();
            if (radius) {
                land += QString(" (radius %1)").arg(*radius);
                if (airless) land += " (cover 0)";
            }
            QString ice = open ? QString() : QString(" (ice %1 %2 %3)")
                .arg(iceReflectance[0]).arg(iceReflectance[1]).arg(iceReflectance[2]);
            if (!open && continuous) {
                if (!wish.solidFacets) {
                    facetNote = "This renderer lacks solid-facets. The solid sea stays diffuse.";
                } else if (const auto facets = wish.solidFacets(body)) {
                    ice += QString(" (solid-facets %1 %2)").arg(facets->index, 0, 'g', 15).arg(facets->rmsSlope, 0, 'g', 15);
                    facetNote = "Solid sea reflections use sea-index and sea-rms-slope. " + body["sea-rms-slope"].toObject()["note"].toString();
                } else {
                    facetNote = "Missing or unsupported solid sea index or slope. The solid sea stays diffuse.";
                }
            }
            text.replace(snowy.captured(0), "(snow \"" + file + "\")" + weather + land + ice);
        }
    } else {
        static const QRegularExpression planet(R"(\(planet .*\))"), home(R"(\(camera .*\))");
        if (!planet.match(text).hasMatch()) return {{}, {}, {}, {}, {}, "continents.scene has no planet any more."};
        table = ground == Ground::Ice ? white : none;
        // An older Ray has no word for bare ground. There it is at least a clearing, though not everywhere.
        bareSurface = wish.bare || radius.has_value();
        if (value(body, "thermal-model").isString()) {
            if (wish.thermal) form += wish.thermal(body, thermalNotes);
            else thermalNotes << "This renderer lacks the dry vacuum thermal surface forms. Showing reflected light only.";
        }
        const auto look = bareSurface ? bare + ")" : QString(")\n(clear (box -10000000 -10000000 10000000 10000000))");
        text.replace(planet, QString("(planet (seed 1)") + form + " (snow \"" + snowFile + "\")" + weather + look);
        text.replace(home, mapped ? "(camera (at 0 9000 0) (target 0 8800 -1000))" :
                                    "(camera (at 0 500 900) (target 200 350 -600))");
    }
    useResources(bareSurface && wish.bareResource ? "bare.inc" : "");
    SunBinding binding{};
    if (!putSun(text, frame, now.sun, light, wish.toward, &binding)) return {{}, {}, {}, {}, {}, noSun};
    const auto sunHigh = [&](const sky::Spot& at) {
        const double is = sky::seen(now.sun, at).height / degree;
        if (wish.snapshot) return QString("Primary elevation at the selected epoch is %1 degrees.").arg(plain(is,1));
        return is < 0 ? QString("The sun does not rise there on this day, so ") + (is < -6 ? "it is dark." : "there is only twilight.") : "The hour is our choice: the sun stands " + plain(is, 0) + " degrees high.";
    };
    QStringList said{wet ? "Ray's own planet stands in for " + id + ", with its own size, coasts, " + (coastalPlants ? "plants, " : "") + "air and weather." : "Ray's own mountains stand in for the ground of " + id + ", on a planet as large as the Earth.",
        wish.at ? sunHigh(there)
        : "The place is our choice: " + (dark ? QString(wet ? "a coast at night" : "a summit at night") + ", at the hour with most to see in the sky."
        : wish.place == "orbit" ? "in orbit, where the sun stands " + plain(over / degree, 0) + " degrees high over the ground below."
        : wish.place == "home" ? "a valley, at the hour when the sun stands low at the " + surface + "."
        : (wet ? "a coast in the morning, with the sun " : "a summit in the morning, with the sun ") + plain(sky::seen(now.sun, here).height / degree, 0) + " degrees high.")};
    if (continuous) {
        said[0] = "The sea covers all of " + id + (radius
            ? QString(". Ray applies a radius of %1 m and estimates the seabed.").arg(*radius)
            : QString(". Ray uses an Earth-radius sphere with an estimated seabed."));
        said << radiusNotes;
        if (!wish.at && wish.place != "orbit")
            said[1] = "The surface view starts at the equator and prime meridian. " + sunHigh(here);
    } else if (wet && !gas.isEmpty()) {
        said[0] = "Ray uses its own coastlines on an Earth-radius sphere for " + id + ".";
    }
    if (mapped) {
        said[0] = "Generated dry relief for " + id + (radius
            ? QString(". Ray applies a radius of %1 m and adds local detail.").arg(*radius)
            : QString(". Ray uses an Earth-radius sphere and adds local detail."));
        said << radiusNotes;
        if (landing && !wish.at)
            said[1] = dark ? "Night view at the selected surface location." : sunHigh(there);
        const double scale = map.metadata["renderScale"].toDouble();
        if (scale < 1.) said << "Ray scales relief by " + number(scale) + " to leave room for local detail within its elevation limit.";
    } else if (!map.reason.isEmpty()) said << map.reason;
    if (wish.snapshot) {
        if (!wish.at && wish.place == "orbit") said[1] = "Primary elevation below the orbit is " + plain(over / degree,1) + " degrees.";
        else said[1] = sunHigh(there);
        if (dark) said << "The night viewpoint keeps the selected epoch. This location may be in daylight.";
    } else said << (now.fixed ? "It always turns one side to " + now.about + "." + (dark ? " So its night is another place than its " + surface + "." : "") : "How far " + id + " has turned is made up, as in the orbits.");
    if (wish.sky && !dark)
        for (const auto& o : now.others)
            if (places::dot(places::unit(o.at), now.sun) > std::cos(std::asin(std::min(1., o.radius / places::length(o.at)))))
                if (o.radius / places::length(o.at) > light.size * .27 * degree) said << o.id + " stands before the star, so it would be dark here. In Ray the day goes on.";
    said << light.said();
    const auto water = value(body, "water").toString();
    if (airless) {
        const auto why = atmosphere == "frozen" ? "The atmosphere of " + id + " has frozen out." : id + " has no air.";
        said << why + (wish.air ? " The sky is black by day." : " The sky and the clouds are a stand-in.");
    } else {
        if (atmosphere == "can stay" && !wish.gas && body.contains("gas-scatter"))
            said << "The renderer lacks gas, zero cloud cover or directed sunlight. Using the legacy sky.";
        said << gasNotes;
        if (column) {
            said << "Pressure and gravity imply " + number(*column) + " Earth air columns. Ray uses Earth-like scattering.";
            if (*column > 1.) said << "Ray caps the atmosphere at one Earth column.";
        } else if (gas.isEmpty() && atmosphere == "can stay") {
            said << "Ray uses Earth-like air. The sky does not model this body's pressure or gas mixture.";
        }
        if (clear) said << (cloud.isDouble() ? "The climate predicts clear skies." :
                            "Cloud cover is unavailable. Ray omits clouds in this view.");
        else if (cloud.isDouble()) said << (cloud.toDouble() < .05 ? "Its climate has hardly any clouds. Ray draws a few." : "Clouds cover " + percentOf(cloud.toDouble()) + " of it, as its climate says.");
    }
    said << thermalNotes;
    if (ground == Ground::Sea) {
        if (material) said << "Sea density, surface tension and refractive index use body-level values. Absorption and scattering use defaults.";
        else if (wish.seaMaterial) said << "Incomplete or invalid liquid properties. Ray uses default water.";
        else said << "This renderer did not advertise the liquid material fields. The sea uses default water.";
    } else if (!wet && seaFraction(body).value_or(0.) > 0) {
        said << "The reported sea has no usable phase. Ray substitutes dry terrain.";
    }
    if (!seaFraction(body)) said << "Sea coverage is unknown. Ray uses dry terrain as a stand-in.";
    if (ground == Ground::Ice) said << (water == "frozen" ? "Water is classified as frozen. Ray approximates ice cover with a white surface." : "Its ground is of ice and rock, drawn white.");
    else if (ground == Ground::Rock) said << QString(water.startsWith("boils") ? "Its water boils away, so the ground is bare." : "Its ground is bare rock.") + (bareSurface ? "" : " This Ray gives it the colors of the Earth.");
    else {
        if (!continuous && !table.isEmpty() && table != none) said << "Snow lies where the climate of " + id + " puts it, for more than half of the year.";
        if (ground == Ground::Frozen) said << (open ? "The sea is solid. In this renderer the sea stays open." : "The sea is solid.");
        const double states = value(body, "sea").toDouble(-1);
        if (!facetNote.isEmpty()) said << facetNote.trimmed();
        if (continuous) said << "There is no coastline.";
        else if (states * 100 > mostSea + .5) said << "Its sea covers " + percentOf(states) + " of the ground. In Ray it is 95 %, the most there is.";
        else if (states >= 0 && states * 100 < leastSea - .5) said << "Its sea covers " + percentOf(states) + " of the ground. In Ray it is 3 %, the least there is.";
        else if (states >= 0) said << "Its sea covers " + percentOf(states) + " of the ground, but the coasts are Ray's own.";
    }
    if (profiled && !coastalPlants) {
        if (wish.suppressVegetation) said << "Vegetation is disabled because the local population is unavailable.";
        else if (occupancy == "sterile") said << "The biosphere profile marks this world sterile. Vegetation is disabled.";
        else if (excludePlants) said << "Biosphere occupancy is unknown. Vegetation is disabled.";
        else said << "Life is established. This surface has no vegetation preview.";
    }
    if (wish.sky && (dark || high || wish.place == "orbit")) said << "The background star field is illustrative.";
    // Surveyed anchors use the terrain that Ray actually draws. Local metres
    // map to the east, up and south axes of the scene near its origin.
    // A local solid on a metric ocean needs its own datum-qualified placement.
    // Ray validates the included assembly against the allowed geometry.
    if ((!radius || (continuous && wish.localSolid)) && !wish.at && (wish.names || !wish.place.isEmpty())) {
        for (const auto& node : attachments(star["seed"].toInteger(-1), terrain, id)) {
            if ((!wish.names && wish.place != node.id) || places(text).contains(node.id) ||
                node.id == "globe" || node.id == "moons" || node.id == "there") continue;
            const sky::Spot at{node.latitude * degree, node.longitude * degree};
            const auto origin = frame.inScene(sky::up(at) * (planetRadius + node.height));
            if (places::length(origin) > 50000) continue; // fixed local scenery
            if (!wish.names) {
                text += "(let anchor-x " + plain(origin[0], 5) + ")\n(let anchor-y " + plain(origin[1], 5) +
                        ")\n(let anchor-z " + plain(origin[2], 5) + ")\n(include \"" + node.path + "\")\n";
                said[1] = node.id + " is anchored to " + id + ". " + sunHigh(at);
            }
            using places::operator+;
            text += "(viewpoint " + node.id + " (at " + three(origin + node.eye, 5) + ") (target " +
                    three(origin + node.target, 5) + ") (focal-length " + number(node.lens) + ") (key m))\n";
        }
    }
    for (auto adapt : wish.adapters) adapt(body, text, said);
    said << render.notices;
    auto illumination = sky::illumination(bodies,id,now,wish.snapshot);
    // The full scene stores starsOf(now,star) in this basis. Quick offers
    // report the same rotation without rebuilding the neighbourhood.
    if (!wish.summary && wish.skyPreview && wish.epoch && wish.snapshot && (wish.names || !lights.isEmpty()) &&
        !illumination.isEmpty()) {
        QJsonArray axes;
        for (const auto& v : now.axes) axes.append(QJsonArray{v[0],v[1],v[2]});
        auto primary = illumination.first().toObject();
        const QJsonObject catalogue{{"host",star["seed"]},{"neighborhood",star["neighborhood"].toObject()}};
        QJsonObject frame{{"body",id},{"catalogue",catalogue},{"axes",axes}};
        if (wish.motionPreview) frame["spheres"] = spherePreview(now,wish.guides);
        primary["previewSky"] = frame;
        illumination[0] = primary;
    }
    if (!wish.summary && wish.snapshot && wish.epoch && wish.toward && illumination.size() == 1 &&
        !binding.preview.isEmpty() && stellarOptics(star)) {
        auto primary = illumination.first().toObject();
        const double irradiance = primary["irradianceWm2"].toDouble();
        if (primary["id"] == star["id"] && std::isfinite(irradiance) && irradiance > 0) {
            primary["previewSun"] = binding.preview;
            illumination[0] = primary;
        }
    }
    const auto directional = localLights(bodies,body,star,illumination,wish,plainMapped && bareSurface,
                                         binding,light,text,said);
    QJsonObject preview;
    if (wish.pairPreview && directional.size() == 2 && !binding.preview.isEmpty() &&
        directional.first().toObject()["enabled"].toBool()) {
        auto primary = binding.preview;
        primary["id"] = star["id"];
        preview = {{"primary",primary},{"directional",directional.last()}};
    }
    const QString groundName = mapped || radius ? terrain : continuous ? "continuous sea" : wet ? "coasts " + share : "mountains";
    return {text, table, lights, groundName, said, {}, stand, true, illumination, render.records, terrainInfo, directional, preview,
            profiled && coastalPlants && !radius && !bareSurface ? percent : 0};
}
