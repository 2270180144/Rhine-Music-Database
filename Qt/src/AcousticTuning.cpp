#include "AcousticTuning.h"
#include "ResponsiveHudCanvas.h"
#include "DspSettings.h"
#include <algorithm>

namespace AcousticTuning {
namespace {
struct Tab {
    const char *id;
    const char *label;
};
constexpr Tab tabs[]{
    {"engine", "引擎"}, {"eq", "均衡器"}, {"dynamics", "动态"}, {"fx", "效果"}, {"volume", "音量"}};
using Row = SettingsCard::RowModel;

QJsonArray tint(QJsonArray color, double alpha) {
    color[3] = alpha;
    return color;
}

// 只展示十段编辑器的设定值。内置架式滤波器用参数说明，避免误画成十段频响。
void curve(ResponsiveHudCanvas &c, QRectF plot, const QVector<const Row *> &bands) {
    const auto dx = plot.width() / 9.;
    const auto mid = plot.center().y();
    for (int i = 0; i <= 4; ++i) {
        c.fill({plot.left(), plot.top() + plot.height() * i / 4., plot.width(), 1},
               tint(c.ink, i == 2 ? .52 : .13));
    }
    QString path;
    double last = mid;
    QVector<QPointF> points;
    for (int i = 0; i < 10; ++i) {
        const double x = plot.left() + i * dx;
        const double y = mid - (bands.size() == 10 ? bands[i]->value.integer : 0) * plot.height() / 24.;
        c.fill({x, plot.top(), 1, plot.height()}, tint(c.ink, .14));
        const int hz = DspSettings::frequencies[i];
        c.centered(hz < 1000 ? QString::number(hz) : QString::number(hz / 1000) + "k", x, plot.bottom() + 15,
                   11, "regular", c.muted);
        if (i == 0) {
            path = QStringLiteral("M %1 %2").arg(x).arg(y);
        } else {
            path += QStringLiteral(" C %1 %2 %1 %3 %4 %3").arg(x - dx * .5).arg(last).arg(y).arg(x);
        }
        last = y;
        points.append({x, y});
    }
    c.commands.append(QJsonArray{
        "fill-path",
        path + QStringLiteral(" L %1 %2 H %3 Z").arg(plot.right()).arg(plot.bottom()).arg(plot.left()),
        tint(c.amber, .11)});
    c.commands.append(QJsonArray{"path", path, 2.3, c.ink});
    for (auto p : points) {
        c.roundedFill({p.x() - 3.4, p.y() - 3.4, 6.8, 6.8}, 3.4, c.amber);
    }
}
}

QString tabFor(const QString &id) {
    if (id == "dsp-crossfeed" || id == "dsp-space") {
        return "fx";
    }
    if (id == "dsp-compressor" || id == "dsp-limiter") {
        return "dynamics";
    }
    return "eq";
}
bool validTab(const QString &tab) {
    return std::any_of(std::begin(tabs), std::end(tabs), [&](Tab entry) { return tab == entry.id; });
}

double paint(ResponsiveHudCanvas &c, SettingsCard::Model &model, QRectF view, const QString &tab,
             const QString &focus, const QString &target, double touch) {
    QHash<QString, const Row *> rows;
    QVector<const Row *> bands;
    for (const auto &section : model.sections) {
        for (const auto &row : section.rows) {
            rows.insert(row.descriptor->id, &row);
            if (row.descriptor->id.startsWith("dsp-band-")) {
                bands.append(&row);
            }
        }
    }
    if (!rows.contains("dsp-eq")) {
        return 0.;
    }
    const bool wide = view.width() >= 700;
    const double size = model.desktop ? 17. : 14.;
    if (c.ink[0].toDouble() < .5) {
        c.muted = {.32, .35, .31, 1.};
    }
    const auto panel = c.glass() ? tint(c.surface, .77) : c.surface;
    const auto edge = tint(c.ink, .22);
    const QRectF hint(view.left(), view.top(), view.width(), 36);
    c.fill(hint, panel);
    c.fill({hint.left(), hint.top(), 3, 36}, c.amber);
    c.text("Flick DSP", hint.left() + 14, hint.top() + 9, size - 1, 115, "demibold");
    c.rightText(rows["dsp-eq"]->descriptor->restartHint, hint.right() - 14, hint.top() + 9, size - 1,
                "regular", c.muted);
    view.adjust(0, 42, 0, 0);
    const double tabHeight = std::max(touch, 46.);
    const double w = view.width() / 5.;
    for (int i = 0; i < 5; ++i) {
        const auto &entry = tabs[i];
        const bool active = tab == entry.id;
        const auto action = QStringLiteral("settings:tuning:") + entry.id;
        const QRectF r(view.left() + i * w, view.top(), w, tabHeight);
        c.fill(r, active ? tint(c.amber, .13) : panel);
        c.border(r, focus == action ? c.ink : edge);
        if (active) {
            c.fill({r.left(), r.bottom() - 3, w, 3}, c.amber);
        }
        c.centered(entry.label, r.center().x(), r.center().y(), size, active ? "demibold" : "regular",
                   active ? c.ink : c.muted);
        c.hit(r.intersected(view), action, entry.label);
    }
    view.adjust(0, tabHeight, 0, 0);
    const double gap = 18.;
    const double width = wide ? (view.width() - gap) * .5 : view.width();
    const double inner = width - 32;
    const double pitch = wide ? 49. : 26. + touch;
    const double choicesHeight = 76. + touch;
    // 两次使用相同的几何计算，先定位搜索结果并限制滚动，再生成可见控件与命中区。
    double maximum = 0.;
    for (bool draw : {false, true}) {
        double x = view.left(), y = view.top() + 12 - (draw ? model.scroll : 0.);
        double leftEnd = y;
        auto column = [&] {
            if (wide) {
                leftEnd = y;
                x += width + gap;
                y = view.top() + 12 - (draw ? model.scroll : 0.);
            }
        };
        auto section = [&](QString code, QString title, QString note, double height) {
            if (draw) {
                c.fill({x, y + 6, 42, 23}, c.ink);
                c.centered(code, x + 21, y + 17.5, 12, "bold", c.paper);
                c.text(title, x + 52, y + 7, size + 1, inner - 48, "demibold");
                if (c.measure(note, 11) + c.measure(title, size + 1, "demibold") + 70 < width) {
                    c.rightText(note, x + width, y + 11, 11, "regular", c.muted);
                }
                const QRectF box(x, y + 42, width, height);
                c.fill(box, panel);
                c.border(box, edge);
            }
            y += 42;
        };
        auto locate = [&](const QString &id) {
            if (!draw && id == target) {
                model.scroll = std::max(0., y - view.top() - 48);
            }
        };
        auto button = [&](QRectF r, QString label, QString action, bool selected) {
            if (!draw) {
                return;
            }
            c.fill(r, selected ? c.ink : tint(c.ink, .025));
            c.border(r, focus == action ? c.amber : edge);
            c.centered(label, r.center().x(), r.center().y(), size - 1, "demibold",
                       selected ? c.paper : c.ink);
            if (focus == action) {
                c.fill({r.x(), r.bottom() - 3, r.width(), 3}, c.amber);
            }
            c.hit(r.intersected(view), action, label);
        };
        auto choice = [&](QString id) {
            const auto &row = *rows.value(id);
            locate(id);
            const bool toggle = row.descriptor->storage == SettingsSchema::StorageType::OnOff;
            if (draw) {
                c.text(row.descriptor->titleZh, x + 16, y + 12, size, inner - 70, "demibold");
                c.text(row.descriptor->description, x + 16, y + 38, 12, inner - (toggle ? 66 : 0), "regular",
                       c.muted);
            }
            if (toggle) {
                const bool on = row.value.canonical == "on";
                button({x + width - 74, y + (66 - touch) / 2, 60, touch}, on ? "开启" : "关闭",
                       "settings:toggle:" + id, on);
                y += 66;
            } else {
                const double cell = (inner + 6) / row.choices.size();
                int i = 0;
                for (auto &opt : row.choices) {
                    const QString label = opt.value == "custom"  ? "自定义"
                                          : opt.value == "bass"  ? "低音"
                                          : opt.value == "voice" ? "人声"
                                                                 : opt.label;
                    button({x + 16 + i++ * cell, y + 64, cell - 6, touch}, label,
                           row.descriptor->binding.actionPrefix + opt.value,
                           row.value.canonical == opt.value);
                }
                y += choicesHeight;
            }
        };
        auto meter = [&](QString title, QString value, double fraction, const Row *row = nullptr) {
            const double h = row || value == "—" ? pitch : 58.;
            if (row) {
                locate(row->descriptor->id);
            }
            if (draw && y + h > view.top() && y < view.bottom()) {
                const auto ink = row ? c.ink : c.muted;
                c.text(title, x + 16, y + 6, size - 1, inner - 75, "demibold", ink);
                c.rightText(value, x + width - 16, y + 6, size - 1, "regular", ink);
                const double cy = y + h - (wide ? 13. : row ? touch / 2 : 20.);
                const double hitTop = y + h - touch;
                const double start = x + (row ? touch + 16 : 18), length = width - 2 * (start - x);
                c.fill({start, cy - 1, length, 2}, tint(c.ink, .29));
                if (row) {
                    c.fill({start, cy - 1, length * fraction, 2.5}, c.amber);
                    const auto prefix = row->descriptor->binding.actionPrefix;
                    if (row->descriptor->id.startsWith("dsp-band-")) {
                        c.centered(row->descriptor->description, x + width / 2, y + 15, 11, "regular",
                                   c.muted);
                    }
                    const auto count = row->numericValues.size();
                    const double step = length / (count - 1);
                    for (int i = 0; i < count; ++i) {
                        const auto value = QString::number(row->numericValues[i]);
                        const auto l = start + std::max(0., i - .5) * step;
                        const auto r = std::min(start + length, start + (i + .5) * step);
                        c.hit(QRectF(l, hitTop, r - l, touch).intersected(view), prefix + value,
                              title + " " + value + " dB");
                    }
                    for (bool plus : {false, true}) {
                        const auto next = plus ? row->incrementValue : row->decrementValue;
                        const auto route = prefix + next;
                        QRectF key(plus ? x + width - 10 - touch : x + 10, hitTop, touch, touch);
                        c.centered(plus ? "+" : "−", key.center().x(), cy, 20, "regular",
                                   next.isEmpty() ? c.muted : c.ink);
                        if (!next.isEmpty()) {
                            if (focus == route) {
                                c.border(key, c.amber);
                            }
                            c.hit(key.intersected(view), route, title + " " + next + " dB");
                        }
                    }
                }
                c.roundedFill({start + length * fraction - 4.5, cy - 4.5, 9, 9}, 4.5, ink);
            }
            y += h;
        };
        auto gain = [&](const Row *row, QString name) {
            const auto &d = *row->descriptor;
            meter(name, row->label, double(row->value.integer - d.minimum) / (d.maximum - d.minimum), row);
        };
        auto info = [&](QString code, QString title, QString note, QString text) {
            section(code, title, note, 58);
            if (draw) {
                c.text(text, x + 16, y + 19, size - 1, inner, "regular", c.ink);
            }
            y += 74;
        };
        if (draw) {
            c.save();
            c.clip(view);
        }
        if (tab == "eq") {
            section("EQ", "均衡器", "PREAMP / GRAPHIC", choicesHeight + 166 + pitch + 10);
            choice("dsp-eq");
            if (draw) {
                const auto preset = rows["dsp-eq"]->value.canonical;
                const QString note = preset == "bass"     ? "低架 105 Hz · +4 dB"
                                     : preset == "voice"  ? "200 Hz −2 dB  /  2.5 kHz +3 dB"
                                     : preset == "custom" ? "十段增益  /  ±12 dB"
                                                          : "均衡器关闭  /  0 dB";
                c.text(note, x + 16, y, 12, inner, "regular", c.muted);
                if (preset == "bass" || preset == "voice") {
                    c.centered(preset == "bass" ? "预设增益  −4 dB" : "预设增益  −3 dB", x + width / 2,
                               y + 83, size + 2, "demibold");
                } else {
                    curve(c, {x + 25, y + 29, width - 50, 105}, bands);
                }
            }
            y += 166;
            gain(rows["dsp-gain"], "前置放大 · 正增益自动限幅");
            y += 26;
            info("AEQ", "AutoEQ", "未接入", "按耳机型号匹配校正曲线");
            auto tone = [&] {
                section("BMT", "音调控制", "预览", 184);
                for (auto title : {"低音", "中音", "高音"}) {
                    meter(title, "0 dB", .5);
                }
                y += 26;
            };
            if (wide) {
                column();
            } else {
                tone();
            }
            section("GEQ", "图形均衡器", bands.isEmpty() ? "选择自定义后可调节" : "10 BAND / 32 Hz — 16 kHz",
                    10 * pitch + 12);
            y += 5;
            for (int i = 0; i < 10; ++i) {
                const auto hz = DspSettings::frequencies[i];
                const auto label =
                    hz < 1000 ? QString::number(hz) + " Hz" : QString::number(hz / 1000) + " kHz";
                if (bands.size() == 10) {
                    gain(bands[i], label);
                } else {
                    meter(label, "—", .5);
                }
            }
            y += 23;
            if (wide) {
                std::swap(y, leftEnd);
                x = view.left();
                tone();
            }
        } else if (tab == "dynamics") {
            section("CO", "压缩器", "COMPRESSOR / 固定参数", 366);
            choice("dsp-compressor");
            meter("阈值", "−18 dB", .5);
            meter("压缩比", "3.0 : 1", .18);
            meter("启动时间", "12 ms", .12);
            meter("释放时间", "140 ms", .26);
            meter("补偿增益", "0 dB", .5);
            y += 26;
            column();
            section("LM", "限幅器", "LIMITER / 固定参数", 250);
            choice("dsp-limiter");
            meter("输入增益", "0 dB", 0);
            meter("输出上限", "−0.8 dB", .92);
            meter("释放时间", "80 ms", .22);
            y += 26;
            if (rows["dsp-gain"]->value.integer > 0) {
                info("LM", "自动限幅", "PREAMP", "正增益会自动启用限幅器");
            }
        } else if (tab == "fx") {
            section("FX", "空间效果", "SPATIAL", choicesHeight + 66);
            choice("dsp-space");
            choice("dsp-crossfeed");
            y += 16;
            if (wide) {
                info("CV", "卷积脉冲响应", "未接入", "导入脉冲响应，模拟空间声学特性");
            }
            column();
            section("FX", "效果参数", "预览", 532);
            meter("平衡", "中央", .5);
            meter("延迟倍率", "1.00×", .33);
            meter("阻尼", "35%", .35);
            meter("滤波", "6.8 kHz", .36);
            meter("延迟", "240 ms", .14);
            meter("空间", "55%", .55);
            meter("混合", "25%", .25);
            meter("反馈", "35%", .35);
            meter("宽度", "100%", .5);
            y += 26;
            if (!wide) {
                info("CV", "卷积脉冲响应", "未接入", "导入脉冲响应，模拟空间声学特性");
            }
        } else if (tab == "engine") {
            info("AU", "音频处理", "ENGINE", "Flick DSP  /  Rust");
            column();
            info("DL", "USB 音频 UAC2", "未接入", "设备、输出格式与 DSD 选项");
        } else {
            info("VOL", "音量扩展", "未接入", "提高最大音量并控制削波");
            column();
            info("FA", "淡入淡出", "未接入", "调整暂停和恢复播放时的过渡时长");
        }
        if (draw) {
            c.restore();
        } else {
            maximum = std::max(0., std::max(y, leftEnd) - view.bottom());
            model.scroll = std::clamp(model.scroll, 0., maximum);
        }
    }
    return maximum;
}
}
