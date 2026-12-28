#pragma once
#include <QDataStream>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonObject>
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <map>
#include <stdexcept>
#include <string_view>

namespace looks {
// Surface stream version 1. A bounded per-reply palette avoids repeating
// model names for each placement. All chart coordinates are half-open.
class RegionRecords {
    QJsonArray models;
    std::map<std::pair<QString,int>,int> indices;
    QByteArray records;
    QDataStream wire;
    quint32 count=0;

    // Optional parallel rows. Stable ids and coordinates stay in records,
    // so an accepted placement can be inspected without a second query.
    QString revision;
    QJsonArray measurements, labels;
    QByteArray rows;
    QDataStream facts{&rows,QIODevice::WriteOnly};
    quint32 described=0;

public:
    quint32 size() const { return count; }
    static constexpr quint16 noParent=65535, externalParent=65534;
    RegionRecords() : wire(&records,QIODevice::WriteOnly) {
        wire.setByteOrder(QDataStream::LittleEndian);
        wire.setFloatingPointPrecision(QDataStream::SinglePrecision);
        wire << count;
    }
    void beginFacts(const QString& provider,const QJsonArray& fields) {
        if (provider.isEmpty() || fields.isEmpty() || fields.size()>4 || count || !revision.isEmpty())
            throw std::runtime_error("Invalid surface facts header");
        revision=provider;
        measurements=fields;
        facts.setByteOrder(QDataStream::LittleEndian);
        facts.setFloatingPointPrecision(QDataStream::SinglePrecision);
    }
    quint8 label(const QJsonObject& item) {
        if (labels.size()>=256) throw std::runtime_error("Too many surface labels");
        labels.append(item);
        return quint8(labels.size()-1);
    }
    quint16 append(const std::string& id,const QString& name,int variant,double x,double z,
                   double scale,double turn,bool secondary) {
        const auto [it,inserted] = indices.try_emplace({name,variant},int(models.size()));
        if (inserted) models.append(QJsonArray{name,variant});
        if (id.empty() || id.size()>128 || it->second>255 || count>=32768 ||
            !(x>=0 && x<128 && z>=0 && z<128 && scale>=.01 && scale<=2 && turn>=-360 && turn<=360))
            throw std::runtime_error("Invalid surface record");
        wire << quint8(id.size());
        wire.writeRawData(id.data(),int(id.size()));
        // Avoid rounding right onto the excluded east or south boundary.
        wire << quint8(it->second) << quint8(secondary)
             << std::min(127.99999f,float(x)) << std::min(127.99999f,float(z))
             << std::max(.010001f,float(scale)) << float(turn);
        return quint16(count++);
    }
    void describe(quint8 index,std::initializer_list<double> values,
                  quint16 parent=noParent,std::string_view external={}) {
        const bool validLink = parent==externalParent ? !external.empty() && external.size()<=128 :
            external.empty() && (parent==noParent || parent<described);
        if (described+1!=count || index>=labels.size() || measurements.size()!=qsizetype(values.size()) || !validLink)
            throw std::runtime_error("Invalid surface facts row");
        facts << index << parent;
        if (parent==externalParent) {
            facts << quint8(external.size());
            facts.writeRawData(external.data(),int(external.size()));
        }
        for (const double value : values) {
            if (!std::isfinite(float(value))) throw std::runtime_error("Invalid surface measurement");
            facts << float(value);
        }
        ++described;
    }
    QJsonObject reply(const QJsonArray& home,const QByteArray& grid,int limited) {
        if (grid.size()!=128 || !wire.device()->seek(0)) throw std::runtime_error("Invalid surface buffer");
        wire << count;
        QJsonObject result{{"home",home},{"rg8",QString::fromLatin1(grid.toBase64())},{"models",models},
                           {"records",QString::fromLatin1(records.toBase64())},{"limited",limited}};
        if (!revision.isEmpty()) {
            if (described!=count || facts.status()!=QDataStream::Ok)
                throw std::runtime_error("Incomplete surface facts");
            result["facts"]=QJsonObject{{"version",1},{"revision",revision},{"labels",labels},
                                        {"measurements",measurements},{"rows",QString::fromLatin1(rows.toBase64())}};
        }
        return result;
    }
};
}
