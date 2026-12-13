#include "AutoEq.h"
#include <QFile>
#include <QRegularExpression>
#include <QSet>

namespace AutoEq {
QString normalize(const QString &name) {
    QString result;
    for (auto c : name) {
        if (c.isLetterOrNumber() || c == '+') {
            result += c.toLower();
        }
    }
    return result;
}
const QList<Entry> &catalog() {
    static const auto entries = [] {
        QList<Entry> result;
        QSet<QString> local;
        QFile data(":/autoeq/autoeq_catalog.json");
        if (data.open(QIODevice::ReadOnly)) {
            for (const auto &v : QJsonDocument::fromJson(data.readAll()).array()) {
                const auto p = v.toObject();
                RhineDspConfig config;
                if (!apply(p, config)) {
                    continue;
                }
                const auto name = p["b"].toString() + " " + p["m"].toString();
                local.insert(normalize(name));
                result.append(
                    Entry{name, normalize(name + " " + p["n"].toString()), p["s"].toString(), p, {}});
            }
        }
        QFile index(":/autoeq/index.md");
        if (!index.open(QIODevice::ReadOnly)) {
            return result;
        }
        const QRegularExpression link(R"(^- \[(.+)\]\(\./(.+)\)$)");
        while (!index.atEnd()) {
            auto m = link.match(QString::fromUtf8(index.readLine()).trimmed());
            if (!m.hasMatch()) {
                continue;
            }
            const auto name = m.captured(1);
            const auto key = normalize(name);
            if (local.contains(key)) {
                continue;
            }
            const auto path = QUrl::fromPercentEncoding(m.captured(2).toUtf8());
            const auto parts = path.split('/');
            if (parts.size() != 3 || parts.last() != name || parts.contains("..") || parts.contains(".") ||
                path.contains('\\')) {
                continue;
            }
            QUrl url("https://raw.githubusercontent.com");
            url.setPath("/jaakkopasanen/AutoEq/7ae0f56d53074872b028649617a22bbb4232feb7/results/" + path +
                        "/" + name + " ParametricEQ.txt");
            result.append(Entry{name, key, parts.first(), {}, url});
        }
        return result;
    }();
    return entries;
}

QJsonObject parse(const QByteArray &bytes) {
    if (bytes.size() > 65536) {
        return {};
    }
    const auto lines = QString::fromUtf8(bytes).trimmed().split('\n', Qt::SkipEmptyParts);
    if (lines.isEmpty()) {
        return {};
    }
    const QRegularExpression head(R"(^Preamp: ([+-]?\d+(?:\.\d+)?) dB$)");
    const auto gain = head.match(lines.front().simplified());
    if (!gain.hasMatch()) {
        return {};
    }
    const QRegularExpression filter(
        R"(^Filter \d+: (ON|OFF) ([A-Z]+) Fc ([+-]?\d+(?:\.\d+)?) Hz Gain ([+-]?\d+(?:\.\d+)?) dB Q ([+-]?\d+(?:\.\d+)?)$)");
    QJsonArray bands;
    for (int i = 1; i < lines.size(); ++i) {
        const auto m = filter.match(lines[i].simplified());
        if (!m.hasMatch()) {
            return {};
        }
        if (m.captured(1) == "ON") {
            bands.append(QJsonArray{m.captured(3).toDouble(), m.captured(4).toDouble(),
                                    m.captured(5).toDouble(), m.captured(2)});
        }
    }
    const QJsonObject profile{{"pa", gain.captured(1).toDouble()}, {"g", bands}};
    RhineDspConfig config;
    return apply(profile, config) ? profile : QJsonObject{};
}
}
