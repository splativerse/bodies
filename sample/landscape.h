#pragma once
#include "sample.h"
#include <QJsonObject>

namespace landscape {
void registerBankProfile(graph::Module&, graph::Providers&);
void registerExposure(graph::Module&, graph::Providers&);
void registerDrainage(graph::Module&, graph::Providers&);
void registerInterface(graph::Module&, graph::Providers&);
void registerExchange(graph::Module&, graph::Providers&);
void registerLoose(graph::Module&, graph::Providers&);
void registerRegolith(graph::Module&, graph::Providers&);
void registerShelf(graph::Module&, graph::Providers&);
void describe(QJsonObject&, const graph::Observation&, const graph::Provider&);
}
