// Adapt a resolved system to Ray's current landscape scenes.
#pragma once
#include "../modules/surface/height_map.h"
#include "../modules/surface/surface.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <functional>
#include <optional>
#include <vector>
namespace sky { struct Snapshot; }
namespace looks {
// Where the camera stands for a place that somebody chose, in degrees. No scene
// knows how high the ground is there, only Ray does.
struct Stand {
    QString planet;               // its name in the addresses of Ray
    double latitude = 0, longitude = 0, heading = 0, pitch = 0;
    std::optional<double> height; // in meters above its zero level, or nothing for on the ground
};
struct Scene {
    QString text;     // the scene file
    QString snow;     // what has to stand in snowFile beside it, or nothing
    QString lights;   // and in lightsFile
    QString ground;   // two scenes with the same ground can keep the camera where it is
    QStringList said; // what the picture does not show, for people
    QString refused;  // why there is no picture. Then the rest is empty
    std::optional<Stand> stand = {}; // if somebody wished for a place. `there` is a viewpoint near it with the right lens
    bool home = true; // the scene starts at a place of its own, in a valley, and not where one goes
    QJsonArray illumination = {}; // geographic directions to stars at this scene hour
    QJsonObject render = {}; // requested and delivered representations by graph id
    QJsonObject terrain = {}; // local metric source actually installed in this scene
    QJsonArray directionalLights = {}; // expected scene inputs, distinct from physical illumination
    QJsonObject previewLights = {}; // a candidate on quick queries, confirmed by the full scene
    int populationSeaPercent = 0; // established profile on the standard partial water plates only
};
struct Map {
    QString file, reason;
    QJsonObject metadata;
    Map(QString path, QString why = {}) : file(path), reason(why) {}
};
struct Wish {
    bool names = false; // quick, and good only to know which places there are
    bool summary = false; // quick epoch row without renderer preview bindings
    bool pairPreview = false;
    bool skyPreview = false;
    bool motionPreview = false;
    bool focusPreview = false;
    bool sky = false;   // whether Ray can draw other bodies in the sky, and stars
    bool bare = false;  // whether Ray can draw ground of one color where nothing grows, and a frozen sea
    bool bareResource = false; // Ray can load bare ground without plant models
    bool air = false;    // whether Ray can take the air away, and the clouds with it
    bool zeroCover = false;
    bool fullSea = false; // continuous surface without a surveyed coast
    std::optional<double> (*airColumn)(const QJsonObject&) = nullptr;
    bool toward = false; // whether Ray takes the way to the sun along the axes of the planet
    bool epoch = false; // whether Ray accepts a physical epoch in the scene
    bool space = false;  // Ray can remove the proxy landscape
    bool guides = false; // Ray accepts an ellipse and a physical reference
    bool pictures = true, rings = true; // legacy --can sky includes both
    // Unrolls a body into a map so many pixels wide, or a ring into a strip (plate). The file, or nothing.
    // Without it each body has one color.
    std::function<Map(const QString& id, int wide)> map = {};
    // Optional layers on the focused distant sphere. Radius in physical metres.
    std::function<QString(double, QJsonObject&, QStringList&)> layers = {};
    QString place = {};      // where somebody wants to go. `night` has another hour than all others
    struct At { double latitude = 0, longitude = 0; bool orbit = false; };
    std::optional<At> at = {}; // or any place, in degrees, on the ground or high above it. Then the hour is that of this place
    // Modules can append local scene forms for solid bodies.
    using Adapter = void (*)(const QJsonObject&, QString&, QStringList&);
    std::vector<Adapter> adapters = {};
    surface::MapWriter heightMap = nullptr;
    surface::Radius radius = nullptr;
    surface::SeaRadius seaRadius = nullptr;
    surface::SeaRadius iceRadius = nullptr;
    bool localSolid = false; // accepts an authored local box on a continuous sea
    QString maps;
    surface::SeaMaterial seaMaterial = nullptr;
    surface::SolidFacets solidFacets = nullptr;
    QString (*thermal)(const QJsonObject&, QStringList&) = nullptr;
    QString (*gas)(const QJsonObject&, QStringList&) = nullptr;
    QString (*directionalCheck)(const QJsonObject&, const QJsonObject&, const QJsonObject&) = nullptr;
    const sky::Snapshot* snapshot = nullptr; // absent for legacy composed lighting
    bool suppressVegetation = false; // a failed population cannot authorize stock plants
};
Scene scene(const QJsonArray& bodies, const QString& id, const QString& scenes, const Wish& wish = {});
// Where snow lies on a body, as a table for Ray, or nothing if no climate is known. Up to 60 ms.
QString snow(const QJsonArray& bodies, const QString& id);
QJsonObject previewFocus(const QJsonArray& bodies, const QString& id, const Wish& wish, double* radiusM = nullptr);
// The names of the places in a scene file, and "home", where it starts.
QStringList places(const QString& text);
constexpr const char *snowFile = "body.snow", *lightsFile = "sky.lights";

struct Sun { double red, green, blue, strength; }; // against the light of the Sun at the Earth
Sun sun(double kelvin, double light);
}
