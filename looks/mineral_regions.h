#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <memory>

namespace looks {
class MineralRegions {
public:
    explicit MineralRegions(const QJsonObject& input);
    ~MineralRegions();
    QJsonObject resolve(const QJsonObject& request);

    QJsonArray declarations;
    QJsonObject files;
    QString bindings;
private:
    struct State;
    std::unique_ptr<State> state;
};
} // namespace looks
