#pragma once
#include <QJsonObject>

// 凭据归调用方会话持有，账号规则不接触播放连接、磁盘或平台密钥存储。
namespace AccountService {
QJsonObject migrateCredential(const QJsonObject &legacy);
QJsonObject storageCredential(const QJsonObject &credentials);
QJsonObject credentialCookies(const QJsonObject &credentials, const QString &provider,
                              const QString &edition);
bool authMatches(const QString &provider, const QJsonObject &cookies, const QJsonObject &secrets,
                 const QString &variant);
void setSecret(QJsonObject &secrets, const QString &path, const QJsonValue &value);
bool hasStoredCredentials(const QJsonObject &credentials);
void logout(QJsonObject &credentials, const QString &provider, const QString &providerVariant);
QJsonObject cookiesFor(const QJsonObject &credentials, const QString &value);
QJsonObject secretsFor(const QJsonObject &credentials, const QString &value);
void setCookiesFor(QJsonObject &credentials, const QString &value, const QJsonObject &cookies);
void setSecretsFor(QJsonObject &credentials, const QString &value, const QJsonObject &secrets);
}
