#pragma once
#include "requirements.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QLocale>
#include <QStringList>

namespace surface {
// Ray accepts a single exponential, clear atmosphere. Keep all extinction
// data in the provider and all display limits in this adapter.
inline QString gas(const QJsonObject& body, QStringList& said) {
    const auto field = [&](const char* key, const char* unit = nullptr) {
        const auto row = body[key].toObject();
        if (unit ? row["unit"] != unit : row.contains("unit")) return QJsonValue(QJsonValue::Undefined);
        return row.value("value");
    };
    const auto fallback = [&](const QString& reason) {
        said << "Using the legacy sky. " + reason;
        return QString{};
    };
    const auto cloud = field("cloud");
    if (cloud.toDouble() > 0) return fallback("The clear gas model cannot display the specified cloud cover.");
    if (body.contains("cloud") && !cloud.isNull() && cloud != 0)
        return fallback("Invalid cloud cover.");
    if (field("ground") != "yes" || field("air") != "can stay" ||
        !(field("pressure","bar").toDouble() > 0 && field("gravity","m/s2").toDouble() > 0 &&
          field("gas-column","molecule/m2").toDouble() > 0))
        return fallback("A positive molecular column over ground with pressure and gravity is required.");
    const auto height = field("gas-height","m").toDouble();
    if (!(height >= 1000 && height <= 20000))
        return fallback("The gas scale height must be between 1000 and 20000 m.");
    const auto scatter = field("gas-scatter").toArray();
    const auto absorb = field("gas-absorb");
    const bool unspecified = absorb.isNull() && !body.contains("gas-absorb-640") &&
                            !body.contains("gas-absorb-550") && !body.contains("gas-absorb-440");
    const auto absorption = unspecified ? QJsonArray{0,0,0} : absorb.toArray();
    if (scatter.size() != 3 || absorption.size() != 3)
        return fallback("The gas model needs complete scattering and absorption spectra.");
    const auto decimal = [](double x) { return QString::number(x, 'f', QLocale::FloatingPointShortest); };
    QStringList scatteringTerms, absorptionTerms;
    for (int i = 0; i < 3; ++i) {
        const auto s = scatter[i].toDouble(-1), a = absorption[i].toDouble(-1);
        if (!(s >= 0 && a >= 0 && s+a <= 8))
            return fallback("Each band needs nonnegative optical depths with total depth at most 8.");
        scatteringTerms << decimal(s);
        absorptionTerms << decimal(a);
    }
    said << "Clear gas uses a single scale height and vertical optical depths at 640, 550 and 440 nm.";
    if (unspecified) said << "Gas absorption is unknown. This preview assumes zero absorption.";
    return QString(" (gas (height %1) (scatter %2) (absorb %3)) (cover 0)")
        .arg(decimal(height), scatteringTerms.join(' '), absorptionTerms.join(' '));
}

inline decltype(&gas) registerGas(graph::Module& module) {
    using Need = graph::Requirement;
    std::vector<Need> needs{{Need::Capability, "ray", "planet", {}, {"cover-zero", "gas"}},
                            {Need::Capability, "ray", "sun", {}, {"toward"}}};
    if (!offered(module, needs)) return nullptr;
    for (auto kind : {"planet","moon"}) {
        for (auto key : {"ground","air","cloud","gas-scatter","gas-absorb",
                         "gas-absorb-640","gas-absorb-550","gas-absorb-440"})
            needs.push_back({Need::Property,kind,key});
        needs.insert(needs.end(), {{Need::Property,kind,"pressure","bar"}, {Need::Property,kind,"gravity","m/s2"},
            {Need::Property,kind,"gas-height","m"}, {Need::Property,kind,"gas-column","molecule/m2"}});
    }
    module.extend("bodies.ray.gas", needs, [](auto&) {});
    return gas;
}
} // namespace surface
