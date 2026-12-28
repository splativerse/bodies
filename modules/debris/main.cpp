#include "ray.h"
#include "registration.h"
#include "../../system/stars.h"
#include <QJsonDocument>
#include <iostream>

namespace {
constexpr auto args = "debris-ray BELT PARENT SECONDS X Y Z DX DY DZ [MAX_M]";
double number(const char* arg) {
    bool ok = false;
    const auto value = QString::fromUtf8(arg).toDouble(&ok);
    if (!ok || !std::isfinite(value)) throw std::invalid_argument("Expected a finite number.");
    return value;
}
void print(const QJsonObject& object) {
    std::cout << QJsonDocument(object).toJson(QJsonDocument::Compact).constData() << '\n';
}
}

int main(int argc, char** argv) try {
    auto module = stars::systems();
    module.extend(debris::rayProvider,debris::registerSample(module),[](auto&) {});
    if (argc == 2 && std::string(argv[1]) == "--schema") {
        auto schema = QJsonDocument::fromJson(QByteArray::fromStdString(graph::schemaOf(module))).object();
        schema["query"] = QJsonObject{{"provider",debris::rayProvider},{"method",debris::rayMethod},{"usage",args},
            {"frame","Parent-centred XZ plane, +Y normal. Positions and range in metres. Direction is normalized."},
            {"result","Geometric opticalDepth and transmission are dimensionless. Path and intervals in metres."}};
        print(schema);
        return 0;
    }
    if (argc != 10 && argc != 11) {
        std::cerr << "Usage: debris-ray --schema\n       " << args << " < resolved-system.jsonl\n";
        return 2;
    }
    const auto id = QString::fromUtf8(argv[1]), parent = QString::fromUtf8(argv[2]);
    const double seconds = number(argv[3]);
    const places::Vec origin{number(argv[4]),number(argv[5]),number(argv[6])};
    const places::Vec direction{number(argv[7]),number(argv[8]),number(argv[9])};
    std::optional<double> limit;
    if (argc == 11) limit = number(argv[10]);
    QJsonObject belt, star;
    std::string line;
    while (std::getline(std::cin,line)) {
        if (line.empty()) continue;
        const auto row = QJsonDocument::fromJson(QByteArray::fromStdString(line)).object();
        if (row.isEmpty()) throw std::invalid_argument("Expected one resolved JSON object per line.");
        if (row["id"] == id || row["id"] == parent) {
            auto& target = row["id"] == id ? belt : star;
            if (!target.isEmpty()) throw std::invalid_argument("Ambiguous entry ID.");
            target = row;
        }
    }
    if (belt.isEmpty() || star.isEmpty() || belt["parent"] != parent)
        throw std::invalid_argument("Expected the named belt and its parent in the same catalogue.");
    print(debris::ray(belt,star,seconds,origin,direction,limit));
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
