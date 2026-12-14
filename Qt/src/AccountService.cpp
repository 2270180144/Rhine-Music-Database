#include "AccountService.h"
#include "ProviderRegistry.h"
#include <cmath>

namespace {
QJsonValue jsonValueAt(const QJsonObject &root, const QString &path) {
    QJsonValue value(root);
    for (const auto &part : path.split('.', Qt::SkipEmptyParts)) {
        if (!value.isObject()) {
            return {};
        }
        value = value.toObject().value(part);
    }
    return value;
}

void setJsonPath(QJsonObject &root, const QStringList &parts, int index, const QJsonValue &value) {
    if (index >= parts.size()) {
        return;
    }
    if (index == parts.size() - 1) {
        root[parts[index]] = value;
        return;
    }
    auto child = root[parts[index]].toObject();
    setJsonPath(child, parts, index + 1, value);
    root[parts[index]] = child;
}

bool nonEmptyJson(const QJsonValue &value) {
    if (value.isString()) {
        return !value.toString().isEmpty();
    }
    if (value.isArray()) {
        return !value.toArray().isEmpty();
    }
    if (value.isObject()) {
        return !value.toObject().isEmpty();
    }
    return !value.isUndefined() && !value.isNull();
}

bool authPredicateMatches(const QJsonObject &predicate, const QJsonObject &cookies,
                          const QJsonObject &secrets, const QString &variant) {
    if (predicate["allOf"].isArray()) {
        for (const auto &value : predicate["allOf"].toArray()) {
            if (!value.isObject() || !authPredicateMatches(value.toObject(), cookies, secrets, variant)) {
                return false;
            }
        }
        return !predicate["allOf"].toArray().isEmpty();
    }
    if (predicate["anyOf"].isArray()) {
        for (const auto &value : predicate["anyOf"].toArray()) {
            if (value.isObject() && authPredicateMatches(value.toObject(), cookies, secrets, variant)) {
                return true;
            }
        }
        return false;
    }
    if (predicate["cookie"].isString()) {
        const auto value = cookies.value(predicate["cookie"].toString());
        return predicate["nonEmpty"].toBool(true) ? nonEmptyJson(value) : value.isString();
    }
    if (predicate["secret"].isString()) {
        auto path = predicate["secret"].toString();
        path.replace("$variant", variant);
        const auto value = jsonValueAt(secrets, path);
        const auto kind = predicate["kind"].toString();
        if (kind == "string") {
            return value.isString();
        }
        if (kind == "number") {
            return value.isDouble();
        }
        if (kind == "positiveInteger") {
            return value.isDouble() && value.toDouble() > 0 &&
                   std::floor(value.toDouble()) == value.toDouble();
        }
        if (kind == "object") {
            return value.isObject();
        }
        if (kind == "array") {
            return value.isArray();
        }
        return predicate["nonEmpty"].toBool(true) ? nonEmptyJson(value) : !value.isUndefined();
    }
    return false;
}

}

bool AccountService::authMatches(const QString &provider, const QJsonObject &cookies,
                                 const QJsonObject &secrets, const QString &variant) {
    const auto policy = ProviderRegistry::instance().credentialPolicy(provider);
    const auto anyOf = policy["auth"].toObject()["anyOf"].toArray();
    for (const auto &value : anyOf) {
        if (value.isObject() && authPredicateMatches(value.toObject(), cookies, secrets, variant)) {
            return true;
        }
    }
    return false;
}

/**
 * 旧版扁平 cookie jar 按插件 manifest 的 credentials.legacy 映射迁移一次。
 * 未匹配的键保留在 credentials.legacy，插件随后安装时仍可继续迁移。
 */
QJsonObject AccountService::migrateCredential(const QJsonObject &legacy) {
    QJsonObject providers;
    QJsonObject pending;
    if (legacy["version"].toInt() == 2 && legacy["providers"].isObject()) {
        providers = legacy["providers"].toObject();
        pending = legacy["legacy"].toObject();
    } else {
        for (auto it = legacy.begin(); it != legacy.end(); ++it) {
            if (it.key() != "version" && it.key() != "providers") {
                pending.insert(it.key(), it.value());
            }
        }
    }
    const auto apply = [&](const QString &id, bool defaults) {
        const auto policy = ProviderRegistry::instance().credentialPolicy(id)["legacy"].toObject();
        if (policy["default"].toBool() != defaults) {
            return;
        }
        const auto cookieMap = policy["cookies"].toObject();
        const auto secretMap = policy["secrets"].toObject();
        auto entry = providers.value(id).toObject();
        auto cookies = entry["cookies"].toObject();
        auto secrets = entry["secrets"].toObject();
        bool changed = false;
        if (!defaults) {
            for (auto it = cookieMap.begin(); it != cookieMap.end(); ++it) {
                if (pending.contains(it.key())) {
                    cookies.insert(it.value().toString(), pending.take(it.key()));
                    changed = true;
                }
            }
            for (auto it = secretMap.begin(); it != secretMap.end(); ++it) {
                if (pending.contains(it.key())) {
                    const auto value = pending.take(it.key());
                    if (it.value().toString() == "$root" && value.isObject()) {
                        const auto object = value.toObject();
                        for (auto inner = object.begin(); inner != object.end(); ++inner) {
                            secrets.insert(inner.key(), inner.value());
                        }
                    } else if (!it.value().toString().isEmpty()) {
                        secrets.insert(it.value().toString(), value);
                    }
                    changed = true;
                }
            }
        } else {
            for (auto it = pending.begin(); it != pending.end();) {
                if (it.key().startsWith("__")) {
                    ++it;
                    continue;
                }
                cookies.insert(it.key(), it.value());
                it = pending.erase(it);
                changed = true;
            }
        }
        if (changed) {
            entry["cookies"] = cookies;
            if (!secrets.isEmpty()) {
                entry["secrets"] = secrets;
            }
            providers[id] = entry;
        }
    };
    // 显式映射优先，默认来源最后接收剩余扁平键，避免抢走其他来源的 cookie。
    for (const auto &id : ProviderRegistry::instance().ids()) {
        apply(id, false);
    }
    for (const auto &id : ProviderRegistry::instance().ids()) {
        apply(id, true);
    }
    QJsonObject result{{"version", 2}, {"providers", providers}};
    if (!pending.isEmpty()) {
        result["legacy"] = pending;
    }
    return result;
}

/** v2 结构原样保存；旧版降级投影已移除。 */
QJsonObject AccountService::storageCredential(const QJsonObject &credentials) {
    return credentials;
}

/** 返回单个插件可见的 cookie；secret 注入由 manifest credentials.inject 声明。 */
QJsonObject AccountService::credentialCookies(const QJsonObject &credentials, const QString &provider,
                                              const QString &variant) {
    const auto entry = credentials["providers"].toObject()[provider].toObject();
    auto cookies = entry["cookies"].toObject();
    const auto secrets = entry["secrets"].toObject();
    const auto inject = ProviderRegistry::instance().credentialPolicy(provider)["inject"].toObject();
    for (auto it = inject.begin(); it != inject.end(); ++it) {
        const auto rule = it.value().toObject();
        auto path = rule["secret"].toString();
        path.replace("$variant", variant);
        const auto value = jsonValueAt(secrets, path);
        if (value.isUndefined()) {
            continue;
        }
        cookies[it.key()] = rule["object"].toBool() ? QJsonValue(value.toObject()) : value;
    }
    return cookies;
}

QJsonObject AccountService::cookiesFor(const QJsonObject &credentials, const QString &value) {
    return credentials["providers"].toObject()[value].toObject()["cookies"].toObject();
}
void AccountService::setCookiesFor(QJsonObject &credentials, const QString &value,
                                   const QJsonObject &cookies) {
    if (!credentials.contains("version")) {
        credentials["version"] = 2;
    }
    auto providers = credentials["providers"].toObject();
    auto entry = providers[value].toObject();
    entry["cookies"] = cookies;
    providers[value] = entry;
    credentials["providers"] = providers;
}
QJsonObject AccountService::secretsFor(const QJsonObject &credentials, const QString &value) {
    return credentials["providers"].toObject()[value].toObject()["secrets"].toObject();
}
void AccountService::setSecretsFor(QJsonObject &credentials, const QString &value,
                                   const QJsonObject &secrets) {
    if (!credentials.contains("version")) {
        credentials["version"] = 2;
    }
    auto providers = credentials["providers"].toObject();
    auto entry = providers[value].toObject();
    if (secrets.isEmpty()) {
        entry.remove("secrets");
    } else {
        entry["secrets"] = secrets;
    }
    providers[value] = entry;
    credentials["providers"] = providers;
}

void AccountService::setSecret(QJsonObject &secrets, const QString &path, const QJsonValue &value) {
    setJsonPath(secrets, path.split('.', Qt::SkipEmptyParts), 0, value);
}

void AccountService::logout(QJsonObject &credentials, const QString &provider,
                            const QString &providerVariant) {
    auto providers = credentials["providers"].toObject();
    const auto variants = ProviderRegistry::instance().variants(provider);
    if (variants.isEmpty()) {
        providers.remove(provider);
    } else {
        // 变体凭据按 variant 分槽；退出当前变体不能清除同来源的其他变体登录态。
        auto entry = providers.value(provider).toObject();
        auto secrets = entry["secrets"].toObject();
        secrets.remove(providerVariant);
        entry["cookies"] = QJsonObject{};
        if (secrets.isEmpty()) {
            providers.remove(provider);
        } else {
            entry["secrets"] = secrets;
            providers[provider] = entry;
        }
    }
    credentials["providers"] = providers;
}

bool AccountService::hasStoredCredentials(const QJsonObject &credentials) {
    const auto providers = credentials["providers"].toObject();
    for (const auto &value : providers) {
        const auto entry = value.toObject();
        if (!entry["cookies"].toObject().isEmpty() || !entry["secrets"].toObject().isEmpty()) {
            return true;
        }
    }
    return false;
}
