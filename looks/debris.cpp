#include "debris.h"
#include "graph.h"
#include <QRegularExpression>
#include <algorithm>

bool looks::registerDebris(graph::Module& module) {
    using Need = graph::Requirement;
    std::vector<Need> physics{
        {Need::Property, "star", "mass", "earth"},
        {Need::Property, "belt", "inner", "km"}, {Need::Property, "belt", "outer", "km"},
        {Need::Property, "belt", "mass", "earth"}, {Need::Property, "belt", "largest", "m"},
        {Need::Property, "belt", "inclination", "degree"}, {Need::Property, "belt", "eccentricity"},
        {Need::Property, "belt", "ice"}, {Need::Property, "belt", "bodies"}};
    module.extend("bodies.debris.sample", physics, [](auto&) {});
    std::vector<Need> forms{
        {Need::Capability,"ray","planet",{},{"ground","frame-canonical"}},
        {Need::Capability,"ray","sun",{},{"toward","color","intensity","ambient","radius"}},
        {Need::Capability,"ray","distant",{},{"at","r","color","light","focus"}},
        {Need::Capability,"ray","camera"}, {Need::Capability,"ray","viewpoint"},
        {Need::Capability,"ray","physics"}, {Need::Capability,"ray","render"}};
    for (const auto& need : forms)
        if (!module.supports(need.kind,need.name,need.fields)) return false;
    forms.insert(forms.end(), physics.begin(), physics.end());
    forms.push_back({Need::Property,"star","temperature","K"});
    forms.push_back({Need::Property,"star","radius","earth"});
    forms.push_back({Need::Property,"star","luminosity","sun"});
    module.extend("bodies.debris.orbit", forms, [](auto&) {});
    return true;
}

namespace {
places::Vec point(const QJsonObject& member) {
    const auto p = member["positionM"].toArray();
    return {p[0].toDouble(), p[1].toDouble(), p[2].toDouble()};
}
QString scalar(double x) { return QString::number(x,'g',16); }
QString xyz(const places::Vec& v) { return scalar(v[0])+" "+scalar(v[1])+" "+scalar(v[2]); }
}

looks::Scene looks::debrisView(const QJsonObject& belt, const QJsonObject& star,
                              const QJsonObject& distribution, const Wish& wish, bool available) {
    using namespace places;
    if (distribution.contains("refused")) return {{},{},{},{},{},distribution["refused"].toString()};
    if (!available) return {{},{},{},{},{},"This renderer lacks a scaled space view."};
    if (wish.at || (!wish.place.isEmpty() && wish.place != "orbit"))
        return {{},{},{},{},{},"The belt offers an orbit around its largest member."};
    const auto members = distribution["members"].toArray();
    if (members.isEmpty()) return {{},{},{},{},{},"No resolved members."};
    const auto first = members.first().toObject();
    const auto origin = point(first);
    auto lamp = orbitSun(star,origin);
    if (lamp.isEmpty()) return {{},{},{},{},{},"Unknown stellar illumination."};

    // Translate before scaling. One sample is one sphere at its own diameter.
    // Multiplicity describes a population and cannot inflate a visible radius.
    constexpr double distance = 1.e7;
    const double metres = first["diameterM"].toDouble() / (.6*distance);
    // The camera survives a clock change. Keep the origin on the same
    // member with axes parallel to the parent frame as illumination turns.
    const Vec eye{0,9.e7,0}, center = eye + Vec{.6*distance,0,-.8*distance};
    const auto view = "(at " + xyz(canonicalCamera(eye)) + ") (target " + xyz(canonicalCamera(center)) + ")";
    looks::Scene scene;
    scene.home = false;
    scene.ground = "space around " + first["id"].toString();
    scene.text = "(physics off)\n(render (caustics off) (focal-length 24))\n(planet (ground off) (frame canonical))\n" + lamp
        + "\n(camera " + view + ")\n(viewpoint orbit " + view + " (focal-length 24) (key o))\n";
    const auto shade = scalar(.12 + .45*belt["ice"].toObject()["value"].toDouble());
    const auto count = std::min<int>(16, members.size());
    for (int i=0; i<count; ++i) {
        const auto member = members[i].toObject();
        const auto id = member["id"].toString();
        static const QRegularExpression identifier(QRegularExpression::anchoredPattern("[A-Za-z0-9_.-]+"));
        if (!identifier.match(id).hasMatch()) return {{},{},{},{},{},"Invalid debris member identifier."};
        const auto at = point(member);
        const auto relative = center + (at - origin)*(1/metres);
        const auto radius = .5*member["diameterM"].toDouble()/metres;
        scene.text += "(distant \"" + id + "\" (at " + xyz(relative) + ") (r " + scalar(radius) + ")"
            + (i ? QString() : " (focus " + scalar(metres) + ")")
            + " (color " + shade + " " + shade + " " + shade + ") (light (toward " + xyz(unit(at)*-1.)
            + ") (strength " + scalar(dot(origin,origin)/dot(at,at)) + ")))\n";
        scene.render[id] = QJsonObject{{"actual","sphere"},{"radius",radius},{"metresPerUnit",metres}};
    }
    scene.said << "Orbiting " + first["id"].toString() + ", the largest member. Spherical shapes and reflectance are estimates."
               << QString("Showing %1 physical representatives. The optical depth excludes dust.").arg(count);
    return scene;
}
