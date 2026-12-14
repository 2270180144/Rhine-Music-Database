#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QUrl>
#include <QVersionNumber>

// 每次刷新固定一个来源。仅解析发布元数据和构造候选地址，不持有网络或安装状态。
class PluginMarketSource {
  public:
    struct IndexAsset {
        QList<QUrl> urls;
        QByteArray sha256;
    };

    explicit PluginMarketSource(const QUrl &url);
    static QString defaultUrl();
    static QList<QUrl> releaseUrls(const QUrl &url);
    static QList<QUrl> downloadUrls(const QString &url);
    static bool hasReleasePackage(const QJsonObject &release);

    QUrl historyUrl() const;
    QJsonObject newestCompatible(const QJsonArray &history, const QVersionNumber &client,
                                 const QVersionNumber &latest) const;
    QJsonArray packages(const QJsonArray &files, const QString &tag) const;
    IndexAsset indexAsset(const QJsonArray &files, const QString &tag) const;
    QJsonArray parseIndex(const QByteArray &bytes, const QByteArray &expectedHash, const QString &tag) const;

    const QUrl index;
    const bool useMirrors;
    const bool isOfficialMarket;
};
