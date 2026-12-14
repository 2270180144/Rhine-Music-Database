#pragma once
#include "SettingsCard.h"

class ResponsiveHudCanvas;

namespace AcousticTuning {
QString tabFor(const QString &setting);
bool validTab(const QString &tab);
// 正文独立滚动，固定标签栏。返回最大滚动量，model.scroll 同步为裁剪后的偏移。
double paint(ResponsiveHudCanvas &canvas, SettingsCard::Model &model, QRectF viewport, const QString &tab,
             const QString &focus, const QString &target, double touch = 44.);
}
