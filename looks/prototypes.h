#pragma once
#include <life/morphology.h>
#include <QJsonArray>
#include <QJsonObject>
#include <map>

namespace looks {
struct Model { QString name; int variant; double height, radius; };

// Serialize each distinct provider geometry once per scene.
struct Prototypes {
    QJsonArray declarations;
    QJsonObject files;
    QString bindings;
    std::optional<Model> select(const life::Entity&);
private:
    std::map<std::pair<std::string,unsigned>,Model> cache;
};
}
