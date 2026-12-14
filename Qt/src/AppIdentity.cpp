#include "AppIdentity.h"
#include "BuildIdentity.h"

QString AppIdentity::currentVersion() {
#if RHINE_RELEASE_BUILD
    return QStringLiteral(RHINE_VERSION);
#else
    return QStringLiteral(RHINE_COMMIT_SHA);
#endif
}

QString AppIdentity::commitTitle() {
    return QStringLiteral(RHINE_COMMIT_TITLE);
}
