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
/// 主线程同步阻塞（嵌套事件循环）的当前深度；> 0 时不得重建 QML 命中委托。
int synchronousBlockingDepth();
/// 注册主线程阻塞深度从 1 归零时的回调；返回取消注册的句柄函数。
std::function<void()> onSynchronousBlockingCleared(std::function<void()> callback);
struct BlockingScope {
    BlockingScope();
    ~BlockingScope();
    BlockingScope(const BlockingScope &) = delete;
    BlockingScope &operator=(const BlockingScope &) = delete;

  private:
    bool m_counted = false;
};
void run(QObject *context, const QString &root, QJsonObject request, Reply reply);
QJsonObject runSynchronously(const QString &root, QJsonObject request, QString &error);
}
