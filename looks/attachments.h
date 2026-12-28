// Resolve the application's authored scene nodes for one rendered terrain.
// A place selects one assembly. The local scene frame can stay fixed while
// this assembly is present, without pinning the rest of the planet's views.
#pragma once
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <array>

namespace looks {
struct Attachment {
    QString id, path;
    double latitude, longitude, height;
    std::array<double, 3> eye, target;
    double lens;
};

inline QList<Attachment> attachments(qint64 seed, const QString& terrain, const QString& parent) {
    const auto root = qEnvironmentVariable("SPLATIVERSE_RESOURCES");
    if (root.isEmpty() || seed < 0) return {};
    QFile scenes(root + "/placements/" + QString::number(seed) + "/" + terrain + ".jsonl");
    if (!scenes.open(QIODevice::ReadOnly)) return {};
    const QDir assets(root + "/assemblies");
    QFile manifest(assets.filePath("catalog.json"));
    if (!manifest.open(QIODevice::ReadOnly)) return {};
    const auto catalog = QJsonDocument::fromJson(manifest.readAll()).object();
    static const QRegularExpression name("^[a-z][a-z0-9_-]*$"), file("^[a-zA-Z0-9_-]+[.]inc$");
    auto point = [](const QJsonArray& a, std::array<double, 3>& out) {
        if (a.size() != 3) return false;
        for (int i = 0; i < 3; ++i) {
            if (!a[i].isDouble()) return false;
            out[i] = a[i].toDouble();
        }
        return true;
    };
    QList<Attachment> found;
    while (!scenes.atEnd()) {
        const auto row = QJsonDocument::fromJson(scenes.readLine()).object();
        if (row["parent"] != parent || row["kind"] != "scene") continue;
        const auto asset = catalog[row["asset"].toString()].toObject();
        const auto include = asset["file"].toString();
        Attachment item{row["id"].toString(), assets.absoluteFilePath(include),
            row["latitude"].toDouble(91), row["longitude"].toDouble(181), row["height"].toDouble(),
            {}, {}, asset["focalLength"].toDouble()};
        if (!name.match(item.id).hasMatch() || !file.match(include).hasMatch() ||
            !QFile::exists(item.path) || item.path.contains('"') ||
            item.latitude < -90 || item.latitude > 90 || item.longitude < -180 || item.longitude > 180 ||
            !row["height"].isDouble() || item.lens <= 0 || !point(asset["eye"].toArray(), item.eye) ||
            !point(asset["target"].toArray(), item.target) || item.eye == item.target) {
            qWarning("Cannot attach scene %s to %s", qPrintable(item.id), qPrintable(parent));
            continue;
        }
        found << item;
    }
    return found;
}
}
