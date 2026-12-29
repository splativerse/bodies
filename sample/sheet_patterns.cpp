#include "sheet_patterns.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <cstdio>
#include <cstring>

namespace frames::patterns {
namespace {
QByteArray digest(const QByteArray& data) {
    return QCryptographicHash::hash(data,QCryptographicHash::Sha256);
}

// Preserve exact floating point inputs. The endian marker also distinguishes
// the native pixel and depth encodings when a cache directory is shared.
template<typename T> void append(QByteArray& bytes, T number) {
    static_assert(std::is_arithmetic_v<T>);
    bytes.append(reinterpret_cast<const char*>(&number),sizeof number);
}

// Direct-mapped slots bound storage without a shared index or a sweep.
// A collision simply regenerates one entry. Concurrent writers publish by
// atomic rename and every reader checks the key and the complete payload.
class Slot {
    QString path;
    QByteArray key;
    const char* kind;
    bool trace = qEnvironmentVariableIntValue("SPLATIVERSE_ICE_CACHE_TRACE") == 1;

    void report(const char* action) const {
        if (trace) std::fprintf(stderr,"ice-pattern %s %s\n",kind,action);
    }

  public:
    Slot(const char* name, int count, const QByteArray& inputs) : kind(name) {
        if (qgetenv("SPLATIVERSE_ICE_CACHE") == "off") return;
        const auto base = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
        if (!QDir::isAbsolutePath(base)) return;
        QByteArray identity(BODIES_PATTERN_REVISION);
        append(identity,uint32_t(1));
        key = digest(identity+name+inputs);
        const int index = static_cast<unsigned char>(key[0])%count;
        path = QDir(base).filePath(QStringLiteral("splativerse/bodies/ice/%1-%2")
                                   .arg(QString::fromLatin1(name)).arg(index));
    }

    QByteArray read(qsizetype size) const {
        if (path.isEmpty()) return {};
        QFileInfo info(path);
        const auto length = size+2*key.size();
        QFile file(path);
        if (info.isFile() && !info.isSymLink() && info.size() == length && file.open(QIODevice::ReadOnly)) {
            auto bytes = file.read(length+1);
            if (bytes.size() == length && bytes.startsWith(key)) {
                const auto saved = bytes.right(key.size());
                bytes.chop(key.size());
                if (digest(bytes) == saved) {
                    report("hit");
                    return bytes.mid(key.size());
                }
            }
        }
        report("miss");
        return {};
    }

    void write(const QByteArray& payload) const {
        if (path.isEmpty()) return;
        QFileInfo info(path);
        if (info.isSymLink() || (info.exists() && !info.isFile()) || !info.dir().mkpath(".")) return;
        const auto bytes = key+payload;
        QSaveFile file(path);
        if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() &&
            file.write(digest(bytes)) == key.size() && file.commit()) report("stored");
    }
};
} // namespace

bool regional(weather::Sheet& field, uint64_t key, double bands, const weather::RegionalDepths& means) {
    QByteArray inputs;
    append(inputs,key);
    append(inputs,bands);
    for (auto depth : means) {
        append(inputs,uint8_t(depth.has_value()));
        if (depth) append(inputs,*depth);
    }
    const Slot slot("regional",64,inputs);
    constexpr auto count = weather::regionalWidth*weather::regionalHeight;
    const auto data = slot.read(sizeof(double)+count*sizeof(uint16_t));
    if (!data.isEmpty()) {
        double depth;
        std::memcpy(&depth,data.constData(),sizeof depth);
        if (depth > 0 && std::isfinite(depth)) {
            field.depth = depth;
            field.width = weather::regionalWidth;
            field.height = weather::regionalHeight;
            field.precision = weather::regionalPrecision;
            field.pixels.resize(count);
            std::memcpy(field.pixels.data(),data.constData()+sizeof depth,count*sizeof(uint16_t));
            return true;
        }
    }
    if (!weather::distributeRegional(field,key,bands,means)) return false;
    QByteArray payload;
    append(payload,field.depth);
    payload.append(reinterpret_cast<const char*>(field.pixels.data()),count*sizeof(uint16_t));
    slot.write(payload);
    return true;
}

void detail(weather::Sheet& field, uint64_t key, std::optional<double> angularWidth) {
    auto& tile = field.detail;
    tile.repeats = weather::detailRepeats(field,angularWidth);
    if (!tile.repeats) return;
    QByteArray inputs;
    append(inputs,key);
    const Slot slot("detail",16,inputs);
    const auto pixels = slot.read(tile.width*tile.height);
    if (!pixels.isEmpty()) {
        tile.pixels.resize(pixels.size());
        std::memcpy(tile.pixels.data(),pixels.constData(),pixels.size());
        return;
    }
    weather::detailPixels(tile,key);
    slot.write(QByteArray::fromRawData(reinterpret_cast<const char*>(tile.pixels.data()),tile.pixels.size()));
}
} // namespace frames::patterns
