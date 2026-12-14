#pragma once
#include "../audio-dsp/RhineDsp.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <cmath>

namespace AutoEq {
// 配置只在所有滤波器通过校验后生效。曲线的格式沿用 Flick 离线目录。
inline bool apply(const QJsonObject &profile, RhineDspConfig &config) {
    const auto bands = profile["g"].toArray();
    const double gain = profile["pa"].toDouble(100);
    if (bands.isEmpty() || bands.size() > 31 || !(gain >= -24 && gain <= 24)) {
        return false;
    }
    RhineDspConfig copy = config;
    copy.count = 0;
    for (const auto &entry : bands) {
        const auto a = entry.toArray();
        if (a.size() != 4 || !a[1].isDouble()) {
            return false;
        }
        const double hz = a[0].toDouble(), db = a[1].toDouble(), q = a[2].toDouble();
        const auto type = a[3].toString().toUpper();
        const int kind = type == "PK"                    ? 0
                         : type == "LS" || type == "LSC" ? 1
                         : type == "HS" || type == "HSC" ? 2
                                                         : -1;
        if (kind < 0 || !(hz >= 10 && hz <= 24000 && db >= -24 && db <= 24 && q >= .1 && q <= 20)) {
            return false;
        }
        copy.bands[copy.count++] = {float(hz), float(db), float(q), uint32_t(kind)};
    }
    copy.preampDb = float(gain);
    copy.autoEq = 1;
    config = copy;
    return true;
}
struct Entry {
    QString name, normalized, source;
    QJsonObject profile;
    QUrl url;
};
const QList<Entry> &catalog();
QString normalize(const QString &name);
QJsonObject parse(const QByteArray &bytes);
}
