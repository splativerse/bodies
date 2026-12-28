#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <memory>
#include <array>
#include <vector>

namespace looks {
class RegionRecords;
struct GroundOccupancy {
    struct Stem { double x, z, radius; };
    std::array<std::vector<Stem>,64> roots;
    std::array<double,64> fines{}, mat{};
};
class MineralRegions {
public:
    explicit MineralRegions(const QJsonObject& input);
    ~MineralRegions();
    QJsonObject resolve(const QJsonObject& request);
    void append(const QJsonObject& request, RegionRecords&, QByteArray& grid,
                const GroundOccupancy* occupied = nullptr);

    QJsonArray declarations;
    QJsonObject files;
    QString bindings;
private:
    struct State;
    std::unique_ptr<State> state;
};
} // namespace looks
