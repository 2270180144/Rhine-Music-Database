#include "PluginPackage.h"
#include <QRegularExpression>

namespace PluginPackage {
bool validId(const QString &id) {
    static const QRegularExpression pattern(QStringLiteral("\\A[a-z0-9-]{1,40}\\z"));
    return pattern.match(id).hasMatch() && id != "local" && id != "siren" && relativePath(id);
}

bool relativePath(const QString &path) {
    static const QRegularExpression deviceName(
        QStringLiteral("\\A(?:con|prn|aux|nul|com[1-9¹²³]|lpt[1-9¹²³])(?:\\.|\\z)"),
        QRegularExpression::CaseInsensitiveOption);
    if (path.isEmpty() || path.size() > 240 || path.contains('\\') || path.contains(':') ||
        path.contains('%') || path.contains('?') || path.contains('#')) {
        return false;
    }
    for (const auto &part : path.split('/')) {
        if (part.isEmpty() || part == "." || part == ".." || part.endsWith('.') || part.endsWith(' ') ||
            deviceName.match(part).hasMatch()) {
            return false;
        }
        for (const QChar ch : part) {
            if (ch.unicode() < 32 || ch.unicode() == 127) {
                return false;
            }
        }
    }
    return true;
}
}
