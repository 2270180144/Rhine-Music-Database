#pragma once
#include "PluginService.h"

// 统一选择来源。内置描述与已验证插件由 ProviderRegistry 合并。
class MusicProviders {
  public:
    MusicProviders(const QString &root, PlaybackConnection *remote, const bool &offline,
                   const QString &provider, QNetworkAccessManager &network, QCache<QString, QImage> &images);
    static QString routeProvider(const QString &route);
    QString defaultProvider() const;
    void reload();
    PluginInstallSession &installation() {
        return plugins.installer;
    }
    PluginCatalog &catalog() {
        return plugins.catalog;
    }
    // 请求排队时只记录 ID 和关联键。启动完成后由 Host 重新确认会话与凭据。
    enum class RequestState { Ready, Waiting, Failed };
    struct Callbacks {
        std::function<void(const QString &)> ready;
        std::function<void(const QString &, QJsonObject, QString)> reply;
        std::function<void(const QString &, bool)> stopped;
    };
    void bind(QObject *owner, Callbacks callbacks);
    RequestState begin(const QString &id, const QString &key);
    void send(const QString &service, const QString &variant, QJsonObject envelope);
    bool expire(const QString &id) {
        return pending.remove(id);
    }
    void appendDiagnostics(QJsonObject &values) const;
    void restartOnNextRequest() {
        plugins.restartOnNextRequest();
    }
    void shutdown(QObject *owner);
    QImage qualityBadge(const QString &provider, const QString &badge) const {
        return plugins.qualityBadge(provider, badge);
    }

  private:
    void loadSources(bool reloadService);
    QHash<QString, QString> pending;
    QByteArray buffer;
#ifdef Q_OS_WIN
    quint64 m_bridgeGeneration = 0;
    void resolveBridgeProxy(const QJsonObject &message);
#endif
    ThirdPartyPlugins plugins;
};
