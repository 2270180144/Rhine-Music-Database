#pragma once

#include <QJsonObject>
#include <QString>
#include <functional>

class QObject;

// 插件发现、版本比较与候选校验共用的独立 Worker 控制通道。
namespace PluginControl {
using Reply = std::function<void(QJsonObject, QString)>;

QString clientVersion();
QString platform();
void run(QObject *context, const QString &root, QJsonObject request, Reply reply);
QJsonObject runSynchronously(const QString &root, QJsonObject request, QString &error);
}
