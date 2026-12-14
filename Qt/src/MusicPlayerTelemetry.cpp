#include "MusicPlayer.h"
#include "SentryTelemetry.h"

namespace {
QString providerFailureCode(const QJsonObject &failure) {
    for (const auto &key : {"errorKey", "failureReason", "upstreamErrorKey"}) {
        const auto rawCode = failure.value(QLatin1String(key)).toString();
        const auto code = RhineSentry::sanitizedPlaybackFailureCode(rawCode);
        if (code != "unknown") {
            return code;
        }
    }
    return QStringLiteral("provider_request_failed");
}
}

// 只有最终失败才生成上报上下文，重连判定与用户提示留在播放器。
void MusicPlayer::reportFailure(FailureReason reason, const QJsonObject &details) const {
    RhineSentry::PlaybackFailure failure;
    using Stage = RhineSentry::PlaybackFailureStage;
    switch (reason) {
    case FailureReason::LocalAccess:
        failure.stage = Stage::LocalFileAccess;
        failure.code = QStringLiteral("local_file_unreadable");
        break;
    case FailureReason::LocalLoad:
        failure.stage = Stage::MediaLoad;
        failure.code = QStringLiteral("local_media_load_failed");
        break;
    case FailureReason::OnlineLoad:
        failure.stage = Stage::MediaLoad;
        failure.code = QStringLiteral("online_media_load_failed");
        break;
    case FailureReason::MissingSource:
        failure.stage = Stage::MissingSource;
        failure.code = QStringLiteral("provider_source_missing");
        break;
    case FailureReason::Provider:
        failure.stage = Stage::ProviderRequest;
        failure.code = providerFailureCode(details);
        failure.recoverable = details.value(QStringLiteral("retryable")).toBool();
        failure.details = details;
        break;
    case FailureReason::Backend: {
        const auto backendFailureCategory = state.value(QStringLiteral("backendFailureCategory")).toInt();
        failure.stage = RhineSentry::playbackFailureStageForBackendCategory(backendFailureCategory);
        failure.code = RhineSentry::playbackFailureCodeForBackendCategory(backendFailureCategory);
        failure.recoverable = state.value(QStringLiteral("recoverable")).toBool();
        failure.details = QJsonObject{
            {QStringLiteral("recoverable"), state.value(QStringLiteral("recoverable")).toBool()},
            {QStringLiteral("errorCode"), state.value(QStringLiteral("errorCode")).toInt()},
            {QStringLiteral("backendFailureCategory"), backendFailureCategory},
            {QStringLiteral("reportedHttpStatus"), state.value(QStringLiteral("reportedHttpStatus")).toInt()},
            {QStringLiteral("mediaStatus"), state.value(QStringLiteral("mediaStatus")).toInt()},
            {QStringLiteral("sourceKind"),
             RhineSentry::playbackSourceKindName(state.value(QStringLiteral("sourceKind")).toInt())},
        };
        break;
    }
    }
    failure.localSource = current.value(QStringLiteral("provider")) == "local";
    failure.trial = trial || previewRequested;
    failure.recoveryAttempt = m_recoveryAttempts;
    if (m_playAttemptClock.isValid()) {
        failure.attemptElapsedMs = m_playAttemptClock.elapsed();
    }
    if (!m_playAttemptId.isEmpty()) {
        failure.details.insert(QStringLiteral("attemptId"), m_playAttemptId);
    }
    RhineSentry::playbackFailure(failure);
}
