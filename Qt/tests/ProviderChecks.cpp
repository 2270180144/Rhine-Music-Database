#include "AccountService.h"
#include "ProviderRegistry.h"
#include <QDebug>
#include <QTemporaryDir>

// 这个目标只链接 Qt Core，不能依赖插件发现、安装器、运行时或 Host。
int main() {
    QTemporaryDir root;
    if (!root.isValid()) {
        return 1;
    }
    auto &sources = ProviderRegistry::instance();
    const auto coreOnly = [&] {
        return sources.ids() == QStringList{"siren", "local"} &&
               sources.providerForRoute("/native/siren/search") == "siren" &&
               sources.providerForRoute("/native/fixture/search").isEmpty() &&
               sources.providerForRoute("/fixture/song").isEmpty() &&
               sources.credentialPolicy("fixture").isEmpty();
    };
    sources.load(root.path());
    if (!coreOnly()) {
        qCritical() << "Built-in sources failed without plugins";
        return 1;
    }
    const auto entry = [](const QString &id) {
        const QJsonObject policy{
            {"variants", QJsonArray{QJsonObject{{"id", "a"}}, QJsonObject{{"id", "b"}}}},
            {"inject", QJsonObject{{"token", QJsonObject{{"secret", "$variant.token"}}}}}};
        return QJsonObject{
            {"manifest", QJsonObject{{"id", id},
                                     {"display", QJsonObject{}},
                                     {"capabilities", QJsonObject{}},
                                     {"credentials", policy},
                                     {"routes", QJsonObject{{"prefixes", QJsonArray{"/fixture"}}}}}}};
    };
    sources.load(root.path(), {entry("fixture"), entry("siren"), entry("local")});
    if (sources.providerForRoute("/fixture/song") != "fixture" || !sources.manifest("siren").isEmpty() ||
        !sources.manifest("local").isEmpty()) {
        qCritical() << "Plugin route or reserved source isolation failed";
        return 1;
    }
    QJsonObject accounts, secrets;
    AccountService::setSecret(secrets, "a.token", "first");
    AccountService::setSecret(secrets, "b.token", "second");
    AccountService::setSecretsFor(accounts, "fixture", secrets);
    AccountService::logout(accounts, "fixture", "a");
    if (AccountService::secretsFor(accounts, "fixture").contains("a") ||
        AccountService::credentialCookies(accounts, "fixture", "b")["token"] != "second") {
        qCritical() << "Logout affected the wrong variant";
        return 1;
    }
    sources.load(root.path());
    if (!coreOnly() || !AccountService::credentialCookies(accounts, "fixture", "b").isEmpty()) {
        qCritical() << "Removed source left stale routes or secret injection";
        return 1;
    }
    return 0;
}
