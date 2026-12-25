// looks as a program: reads bodies as `system` prints them, and says for each one
// that was asked about what Ray needs to show it. One JSON object on a line.
#include "looks.h"
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCommandLineParser options;
    options.setApplicationDescription("Reads the bodies of a system, one JSON object on a line, and prints for each body what Ray needs to show it.");
    options.addHelpOption();
    options.addPositionalArgument("body", "The bodies to look at, by their id. All of them if none is named.", "[body ...]");
    options.addOptions({{"scenes", "The folder scenes of Ray.", "folder"}, {"quick", "Only whether one can go there, and where to. Without the scene."}});
    options.process(app);
    const auto fail = [](const QString& why) { return std::fprintf(stderr, "%s\n", qPrintable(why)), 1; };
    if (!options.isSet("scenes")) return fail("looks needs --scenes, the folder scenes of Ray.");
    QFile input;
    if (!input.open(stdin, QIODevice::ReadOnly)) return fail(input.errorString());
    QJsonArray bodies;
    QStringList all;
    int number = 0;
    for (const auto& line : input.readAll().split('\n')) {
        ++number;
        if (line.trimmed().isEmpty()) continue;
        QJsonParseError wrong;
        const auto one = QJsonDocument::fromJson(line, &wrong).object();
        if (wrong.error != QJsonParseError::NoError) return fail(QString("Line %1 is no JSON: %2.").arg(number).arg(wrong.errorString()));
        if (!one.contains("id")) continue; // a title or something else about the whole system
        bodies << one, all << one["id"].toString();
    }
    const bool quick = options.isSet("quick");
    const auto asked = options.positionalArguments();
    for (const auto& id : asked.isEmpty() ? all : asked) {
        const auto made = looks::scene(bodies, id, options.value("scenes"), !quick);
        QJsonObject out{{"id", id}};
        if (!made.refused.isEmpty()) out["refused"] = made.refused;
        else {
            out["ground"] = made.ground, out["places"] = QJsonArray::fromStringList(looks::places(made.text));
            if (!quick) {
                out["scene"] = made.text, out["said"] = QJsonArray::fromStringList(made.said);
                QJsonObject files;
                if (!made.snow.isEmpty()) files[looks::snowFile] = made.snow;
                out["files"] = files;
            }
        }
        std::printf("%s\n", QJsonDocument(out).toJson(QJsonDocument::Compact).constData());
    }
    return 0;
}
