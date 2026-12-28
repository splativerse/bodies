#pragma once
#include <sample.h>
#include <QJsonObject>

namespace land {
void registerProviders(graph::Module&, graph::Providers&);
void describe(QJsonObject& output, const graph::Value& cover);
void describeGrowth(QJsonObject& output, const graph::Value& growth);
}
