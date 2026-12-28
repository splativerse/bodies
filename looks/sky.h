// What stands in the sky of a body: its star, and the other bodies of the
// system, where the orbits tab shows them (system/places.h).
//
// With a paused snapshot, all viewpoints use one epoch. Without it, legacy
// compositions can choose the hour at the requested place.
#pragma once
#include "../system/places.h"
#include <QJsonArray>
#include <QHash>
#include <QString>
#include <optional>
#include <vector>

namespace sky {
using places::Vec;

// One explicitly paused physical snapshot per catalogue request. Retain
// parent-relative paths for Spatial and system-frame axes for rendering.
struct Snapshot {
    double seconds;
    bool primaryRelative = false; // the primary moves in a multiple-star system
    QHash<QString, places::Path> paths;
    QHash<QString, std::array<Vec,3>> axes;
    Snapshot(const QJsonArray& bodies, double seconds);
    QJsonObject place(const QString& id) const;
};

// Incident primary radiation before any adaptation to a display.
struct Radiation {
    double distanceAu = 0, lightEarth = 0, angularRadiusDeg = 0;
};
Radiation radiation(const QJsonArray& bodies, const QString& id, const QJsonObject& star, const Snapshot& at);

// A place on a ball, in radians, as in Ray: longitude 0 lies toward z, and east toward x.
struct Spot { double latitude = 0, longitude = 0; };
// A direction as somebody there sees it: above the horizon, and clockwise from north.
struct Seen { double height = 0, azimuth = 0; };
Vec up(const Spot& at);
Seen seen(const Vec& toward, const Spot& at);
Vec toward(const Seen& how, const Spot& at);

// The same ellipse as the Spatial view, in the frame of this sky.
struct Track { Vec center, u, v; };
struct Other {
    QString id, kind, about;     // what it is, and what it circles
    Vec at;                      // from the middle of the body one stands on, along its axes, y to its north pole, in meters
    Vec axis;                    // its own, of length 1
    double radius = 0;           // in meters
    double reach = 0;            // the same, or that of its rings
    std::array<double, 3> color; // the share of light that it sends back
    Vec sun;                     // the way from it to its star, of length 1
    double light = 1;            // which it gets from there, against the light on the body one stands on
    Vec front;                   // the side that it always turns to what it circles, or nothing if it turns freely
    double magnitude = 99;       // as an astronomer would say it. The sun has -26.7
    std::optional<Track> track = {};
    bool classified = true;
};
struct Ring {
    QString id, about;
    double inner = 0, outer = 0; // in meters, grown like all lengths
};
struct Sky {
    Vec sun;                     // toward the star, of length 1
    std::vector<Other> others;
    std::vector<Ring> rings;     // of the others
    std::array<Vec, 3> axes;     // x, y and z of the system (places.h), along those of the body
    bool fixed = false;          // it always turns the same side to what it circles
    QString about;               // and that is this
    std::optional<Vec> focusOriginM; // physical centre in the system frame, before projection
};
// Of a body that has turned so far that the sun stands over longitude 0. Nothing if the data do not say where it stands.
enum class Projection { EarthSize, Physical };
std::optional<Sky> of(const QJsonArray& bodies, const QString& id, const Snapshot* at = nullptr,
                      Projection projection = Projection::EarthSize, bool includeNeighbours = true);
// Is a whole-body view possible? A family view also needs a drawable moon.
bool canFrame(const QJsonArray& bodies, const QString& id, bool family, const Snapshot* at = nullptr);
// A body seen from space, with its sunlit side, its rings and some of its moons. Here
// directions go along the picture: x to the right, y up and z back to the eye, which is where
// places count from. The body itself is one of `others`, so many meters away as `away` says.
struct Before { Sky sky; double grown; }; // grown: one true meter, in those of the picture
std::optional<Before> before(const QJsonArray& bodies, const QString& id, double away, bool family = false, const Snapshot* at = nullptr);
// Unit vectors from the surface frame's origin to each located star.
QJsonArray illumination(const QJsonArray& bodies, const QString& id, const Sky& frame, const Snapshot* at = nullptr);
Sky turned(Sky sky, double noon); // the same when the sun stands over this longitude, in radians

// The share of red, green and blue that a body sends back.
std::array<double, 3> colorOf(const QJsonObject& body);

// The longitude over which the sun has to stand to be this high at a place in the
// morning, or as near to that as it ever gets.
double morning(const Sky& sky, const Spot& at, double height);
// And for a night there, with the sun well down and as many bright bodies up as can be.
double night(const Sky& sky, const Spot& at);

// Where to look, and how wide.
struct View { Seen to; double half = 0; }; // half: the angle from the middle of the picture to its upper edge
// By day toward the parent of a moon, with the sun if both fit, or else toward the sun.
// `open` is where the sea is widest, for a view over it that has the sun not too far to the side.
View byDay(const Sky& sky, const Spot& at, double open);
View byNight(const Sky& sky, const Spot& at);
} // namespace sky
