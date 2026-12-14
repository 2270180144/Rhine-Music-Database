#pragma once

#include <QVariantList>
#include <utility>

/// 同步阻塞（插件校验、市场刷新等）期间嵌套事件循环照常跑帧；若此时发布新的
/// 命中项，QML 会在正在派发的信号处理里重建 Repeater 委托，触发 Qt fail-fast。
/// 阻塞期间只记录最新命中，解除阻塞后再按最新值发布。
class HitsGate {
  public:
    /// true 表示调用方现在应把 value() 发布给 QML。
    bool submit(const QVariantList &hits, bool blocking) {
        if (blocking) {
            if (hits == m_published) {
                // 回到已发布值：待发布项作废，否则解除阻塞时会把过期值发出去。
                m_pending.clear();
                m_pendingSet = false;
                return false;
            }
            m_pending = hits;
            m_pendingSet = true;
            return false;
        }
        m_pending.clear();
        m_pendingSet = false;
        if (hits == m_published) {
            return false;
        }
        m_published = hits;
        return true;
    }

    /// 阻塞结束但暂未跑下一帧时，补发阻塞期间最后记录的待发布命中。
    bool flush() {
        if (!m_pendingSet) {
            return false;
        }
        m_pendingSet = false;
        if (m_pending == m_published) {
            m_pending.clear();
            return false;
        }
        m_published = std::move(m_pending);
        m_pending.clear();
        return true;
    }

    const QVariantList &value() const {
        return m_published;
    }
    bool pending() const {
        return m_pendingSet;
    }

  private:
    QVariantList m_published;
    QVariantList m_pending;
    bool m_pendingSet = false;
};
