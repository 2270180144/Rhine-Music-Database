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
double bandDb(const Row &row) {
    const double db = row.value.raw.toDouble();
    return std::isfinite(db) ? std::clamp(db, -20., 20.) : 0.;
}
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
        const double y = mid - (bands.size() == 10 ? bandDb(*bands[i]) : 0) * plot.height() / 40.;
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
    if (id == "audio-exclusive" || id == "dsp-bypass" || id == "dsp-432") {
        return "engine";
    }
    if (id == "dsp-fade" || id == "dsp-boost" || id == "dsp-protect") {
        return "volume";
    }
    if (id == "dsp-convolver" || id == "dsp-ir-mix" || id.startsWith("dsp-fx-")) {
        return "fx";
    }
    if (id == "dsp-crossfeed" || id == "dsp-space") {
        return "fx";
    }
    if (DspSettings::parameter(id) || id == "dsp-compressor" || id == "dsp-limiter") {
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
    const bool basic = tab == "basic";
    const bool choose = tab == "choose";
    const double cellWidth = wide ? (view.width() - 18) / 2 : view.width();
    if (choose) {
        const double height = std::min(wide ? 224. : 145., (view.height() - 54) / 2);
        const double top =
            view.top() + std::max(4., (view.height() - (wide ? height : 2 * height + 12) - 40) * .32);
        c.text("选择调音模式", view.left(), top, size + 4, view.width(), "demibold", c.ink);
        c.rightText("可随时切换", view.right(), top + 4, size - 2, "regular", c.muted);
        for (int i = 0; i < 2; ++i) {
            const QRectF r(view.left() + (wide ? i * (cellWidth + 18) : 0),
                           top + 38 + (wide ? 0 : i * (height + 12)), cellWidth, height);
            const QString action = i ? "tuning:advanced" : "tuning:basic";
            const QString label = i ? "高级" : "基础";
            c.fill(r, panel);
            c.border(r, focus == action ? c.amber : edge);
            c.fill({r.left(), r.top(), 3, height}, i ? c.ink : c.amber);
            c.text(i ? "02   /   ADVANCED" : "01   /   BASIC", r.left() + 18, r.top() + 14, 12,
                   cellWidth - 40, "demibold", c.muted);
            c.text(label, r.left() + 18, r.center().y() - 16, size + 10, cellWidth - 60, "demibold", c.ink);
            c.icon("right", r.right() - 36, r.center().y() - 8, 16, c.ink);
            c.text(i ? "逐段调节均衡器、动态和空间效果" : "用预设调整音色、耳机和音量", r.left() + 18,
                   r.bottom() - 34, size - 1, cellWidth - 36, "regular", c.ink);
            c.hit(r, action, label);
        }
        model.scroll = 0;
        return 0;
    }
    const QRectF hint(view.left(), view.top(), view.width(), touch);
    c.fill(hint, panel);
    for (int i = 0; i < 2; ++i) {
        const QRectF r(hint.left() + i * 72, hint.top(), 72, touch);
        const bool active = i ? !basic : basic;
        const QString action = i ? "tuning:advanced" : "tuning:basic";
        const QString label = i ? "高级" : "基础";
        c.fill(r, active ? c.ink : panel);
        c.centered(label, r.center().x(), r.center().y(), size - 1, "demibold", active ? c.paper : c.ink);
        if (focus == action) {
            c.border(r, c.amber);
        }
        c.hit(r, action, label);
    }
    const QRectF reset(hint.right() - 106, hint.top(), 106, touch);
    if (!basic) {
        const auto action = "settings:reset-dsp:" + tab;
        c.border(reset, focus == action ? c.amber : edge);
        c.centered("重置本页", reset.center().x(), reset.center().y(), size - 1, "demibold", c.ink);
        c.hit(reset, action, "重置本页");
    }
    const bool bypass = rows["dsp-bypass"]->value.boolean;
    const auto status = bypass  ? QStringLiteral("已旁路")
                        : wide  ? QStringLiteral("Flick DSP   /   播放中自动应用")
                        : basic ? QStringLiteral("播放中自动应用")
                                : QStringLiteral("自动应用");
    c.rightText(status, (basic ? hint.right() : reset.left()) - 12, hint.center().y() - 9, size - 2,
                "regular", c.muted);
    view.adjust(0, touch + 6, 0, 0);
    if (!basic) {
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
    }
    const double gap = 18.;
    const double width = wide ? (view.width() - gap) * .5 : view.width();
    const double inner = width - 32;
    const double pitch = wide ? 49. : 26. + touch;
    const bool automatic = !model.autoEqDetails.isEmpty();
    const auto preamp = rows["dsp-eq"]->value.canonical == "off" && !model.lastEq.isEmpty()
                            ? 0.
                            : std::clamp(model.autoEqGain + rows["dsp-gain"]->value.integer, -24., 24.);
    const bool protectedOutput = rows["dsp-protect"]->value.boolean || preamp > 0;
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
                QString previous;
                if (!basic && id == "dsp-eq" && row.value.canonical == "off") {
                    for (const auto &option : row.choices) {
                        if (option.value == model.lastEq && option.value != "off") {
                            previous = option.value == "custom" && !model.autoEqName.isEmpty()
                                           ? QStringLiteral("AutoEQ")
                                           : option.label;
                        }
                    }
                }
                const bool restore = !previous.isEmpty();
                if (restore) {
                    button({x + width - 176, y + (64 - touch) / 2, 160, touch}, "恢复上次 · " + previous,
                           "settings:restore-eq", false);
                }
                c.text(row.descriptor->titleZh, x + 16, y + 12, size, inner - 70, "demibold");
                c.text(basic && id == "dsp-eq" ? QStringLiteral("选择预设，调整音色和前级增益。")
                       : basic && id == "dsp-space" && row.value.canonical == "fx"
                           ? QStringLiteral("正在使用高级空间效果")
                       : restore ? QStringLiteral("重新启用上次的设置")
                                 : row.descriptor->description,
                       x + 16, y + 38, 12,
                       inner - (restore  ? 168
                                : toggle ? 66
                                         : 0),
                       "regular", c.muted);
            }
            if (toggle) {
                const bool on = row.value.canonical == "on" || (id == "dsp-limiter" && protectedOutput);
                button({x + width - 74, y + (66 - touch) / 2, 60, touch}, on ? "开启" : "关闭",
                       "settings:toggle:" + id, on);
                y += 66;
            } else {
                const bool eq = id == "dsp-eq";
                int i = 0;
                for (const auto &opt : row.choices) {
                    if (basic && (opt.value == "custom" || opt.value == "fx")) {
                        continue;
                    }
                    const int columns = basic ? 3 : 4;
                    const bool second = eq && i >= columns;
                    const double cell = (inner + 6) / (second ? 3 : columns);
                    const auto label = opt.value == "room" ? QStringLiteral("房间") : opt.label;
                    button(
                        {x + 16 + (i % columns) * cell, y + 64 + (second ? touch + 6 : 0), cell - 6, touch},
                        label, row.descriptor->binding.actionPrefix + opt.value,
                        row.value.canonical == opt.value);
                    ++i;
                }
                if (eq) {
                    y += touch + 6;
                }
                y += choicesHeight;
            }
        };
        auto meter = [&](QString title, QString value, double fraction, const Row *row = nullptr,
                         bool enabled = true) {
            const double h = row || value == "—" ? pitch : 58.;
            if (row) {
                locate(row->descriptor->id);
            }
            if (draw && y + h > view.top() && y < view.bottom()) {
                const auto ink = row && enabled ? c.ink : c.muted;
                c.text(title, x + 16, y + 6, size - 1, inner - 75, "demibold", ink);
                c.rightText(value, x + width - 16, y + 6, size - 1, "regular", ink);
                const double cy = y + h - (wide ? 13. : row ? touch / 2 : 20.);
                const double hitTop = y + h - touch;
                const double start = x + (row ? touch + 16 : 18), length = width - 2 * (start - x);
                c.fill({start, cy - 1, length, 2}, tint(c.ink, .29));
                if (row) {
                    c.fill({start, cy - 1, length * fraction, 2.5}, enabled ? c.amber : c.muted);
                    const auto prefix = row->descriptor->binding.actionPrefix;
                    if (row->descriptor->id.startsWith("dsp-band-")) {
                        c.centered(row->descriptor->description, x + width / 2, y + 15, 11, "regular",
                                   c.muted);
                    }
                    // 一条轨道只保留一个命中区域，拖动时使用按下瞬间的范围和步长。
                    const auto &values = row->numericValues;
                    if (values.size() > 1) {
                        c.hit(QRectF(start, hitTop, length, touch).intersected(view),
                              prefix + row->value.canonical, title,
                              {{"tuningTrack", true},
                               {"minimum", values.first()},
                               {"maximum", values.last()},
                               {"step", row->descriptor->step}});
                    }
                    for (bool plus : {false, true}) {
                        auto next = plus ? row->incrementValue : row->decrementValue;
                        if (row->descriptor->id.startsWith("dsp-band-")) {
                            const double db = bandDb(*row);
                            if (db != std::floor(db)) {
                                next = QString::number(plus ? std::ceil(db) : std::floor(db));
                            }
                        }
                        const auto route = prefix + next;
                        QRectF key(plus ? x + width - 10 - touch : x + 10, hitTop, touch, touch);
                        c.centered(plus ? "+" : "−", key.center().x(), cy, 20, "regular",
                                   next.isEmpty() ? c.muted : c.ink);
                        if (!next.isEmpty()) {
                            if (focus == route) {
                                c.border(key, c.amber);
                            }
                            c.hit(key.intersected(view), route, title);
                        }
                    }
                }
                c.roundedFill({start + length * fraction - 4.5, cy - 4.5, 9, 9}, 4.5, ink);
            }
            y += h;
        };
        auto gain = [&](const Row *row, QString name) {
            const auto &d = *row->descriptor;
            const double v = d.id.startsWith("dsp-band-") ? bandDb(*row) : row->value.integer;
            meter(name, QString::number(v) + " dB", (v - d.minimum) / (d.maximum - d.minimum), row);
        };
        auto parameter = [&](const QString &key) {
            const auto *p = DspSettings::parameter(key);
            const auto *row = rows[key];
            QString label = p->label(row->value.integer);
            bool enabled = true;
            if (key == "dsp-boost") {
                label +=
                    QStringLiteral("  +%1 dB").arg(20 * std::log10(row->value.integer / 100.), 0, 'f', 1);
            } else if (key.startsWith("dsp-fx-")) {
                enabled = rows["dsp-space"]->value.canonical == "fx";
            } else if (key == "dsp-input" || key == "dsp-ceiling" || key == "dsp-recovery") {
                enabled = protectedOutput || rows["dsp-limiter"]->value.boolean;
            } else {
                enabled = rows["dsp-compressor"]->value.boolean;
            }
            meter(p->title, label, double(row->value.integer - p->minimum) / (p->maximum - p->minimum), row,
                  enabled);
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
        auto equalizer = [&] {
            section("EQ", "均衡器", "PREAMP / GRAPHIC", choicesHeight + touch + 6 + 166 + pitch + 10);
            choice("dsp-eq");
            if (draw && automatic) {
                c.text(model.autoEqName, x + 16, y + 18, size, inner, "regular", c.ink);
                c.text(model.autoEqDetails, x + 16, y + 50, size - 1, inner, "regular", c.muted);
                c.text(QStringLiteral("AutoEQ %1 dB · 总前级 %2 dB").arg(model.autoEqGain).arg(preamp),
                       x + 16, y + 82, size - 1, inner, "regular", c.ink);
            } else if (draw) {
                c.text(basic && rows["dsp-eq"]->value.canonical == "custom" ? "正在使用高级均衡器"
                       : rows["dsp-eq"]->value.canonical == "off"
                           ? (basic ? "均衡器关闭" : "均衡器关闭 · 调整频段将启用自定义")
                           : "十段增益  /  ±20 dB",
                       x + 16, y, 12, inner, "regular", c.muted);
                curve(c, {x + 25, y + 29, width - 50, 105},
                      rows["dsp-eq"]->value.canonical == "off" ? QVector<const Row *>{} : bands);
            }
            y += 166;
            gain(rows["dsp-gain"], automatic ? "额外增益" : "前置放大 · 正增益自动限幅");
            y += 26;
            locate("dsp-profile");
            section("AEQ", "AutoEQ", "PARAMETRIC", touch + 22);
            if (draw) {
                c.text(model.autoEqName.isEmpty() ? "按品牌或型号查找耳机" : model.autoEqName, x + 16,
                       y + touch / 2 + 3, size - 1, inner - (model.autoEqName.isEmpty() ? 85 : 156),
                       "regular");
            }
            if (!model.autoEqName.isEmpty()) {
                button({x + width - 163, y + 11, 69, touch}, "清除", "settings:autoeq-clear", false);
            }
            button({x + width - 88, y + 11, 72, touch}, "搜索", "settings:autoeq", false);
            y += touch + 38;
        };
        auto spatial = [&] {
            section("FX", "空间效果", "SPATIAL", choicesHeight + 66);
            choice("dsp-space");
            choice("dsp-crossfeed");
            y += 16;
        };
        auto volume = [&] {
            section("VOL", "音量扩展", "100% — 200%", pitch + 76);
            parameter("dsp-boost");
            choice("dsp-protect");
            y += 26;
            if (!basic) {
                column();
            }
            section("FA", "手动暂停与恢复", "FADE", pitch + 12);
            const auto *fade = rows["dsp-fade"];
            meter("淡入淡出时长", QString::number(fade->value.integer) + " ms", fade->value.integer / 1000.,
                  fade);
            y += 28;
        };
        if (basic) {
            section("AU", "音频处理", "Flick DSP  /  Rust", 66);
            choice("dsp-bypass");
            y += 16;
            equalizer();
            column();
            spatial();
            volume();
        } else if (tab == "eq") {
            equalizer();
            auto tone = [&] {
                section("BMT", "音调控制", "BASS / MID / TREBLE", 3 * pitch + 10);
                for (auto key : {"dsp-low", "dsp-mid", "dsp-high"}) {
                    gain(rows[key], rows[key]->descriptor->titleZh);
                }
                y += 26;
            };
            if (wide) {
                column();
            } else {
                tone();
            }
            section("GEQ", "图形均衡器",
                    automatic                                  ? "调整将清除 AutoEQ"
                    : rows["dsp-eq"]->value.canonical == "off" ? "调整将启用自定义"
                                                               : "10 BAND / 32 Hz — 16 kHz",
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
            section("CO", "压缩器", "COMPRESSOR", 76 + 5 * pitch);
            choice("dsp-compressor");
            for (const auto *key :
                 {"dsp-threshold", "dsp-ratio", "dsp-attack", "dsp-release", "dsp-makeup"}) {
                parameter(key);
            }
            y += 26;
            column();
            section("LM", "限幅器", "LIMITER", 76 + 3 * pitch);
            choice("dsp-limiter");
            for (const auto *key : {"dsp-input", "dsp-ceiling", "dsp-recovery"}) {
                parameter(key);
            }
            y += 26;
            if (protectedOutput) {
                info("LM", "自动限幅", "ANTI-CLIPPING", "正增益或防止削波已强制开启限幅器");
            }
        } else if (tab == "fx") {
            spatial();
            auto convolution = [&] {
                section("CV", "卷积脉冲响应", "IR / 16 384 TAPS", 66 + pitch + touch + 54);
                choice("dsp-convolver");
                if (draw) {
                    c.text(model.impulseName.isEmpty() ? "尚未导入 IR" : model.impulseName, x + 16, y + 5,
                           size - 1, inner, "regular", c.muted);
                }
                y += 32;
                button({x + 16, y, inner * .6 - 4, touch}, "选择 IR", "settings:ir-select", false);
                button({x + 20 + inner * .6, y, inner * .4 - 4, touch}, "清除", "settings:ir-clear", false);
                y += touch + 8;
                const auto *mix = rows["dsp-ir-mix"];
                meter("卷积混合", QString::number(mix->value.integer * .1) + "%", mix->value.integer * .001,
                      mix, rows["dsp-convolver"]->value.boolean);
                y += 30;
            };
            if (wide) {
                convolution();
            }
            column();
            section("FX", "效果参数",
                    rows["dsp-space"]->value.canonical == "fx" ? "自定义" : "选择自定义后生效",
                    9 * pitch + 10);
            for (const auto &p : DspSettings::parameters) {
                if (QString::fromLatin1(p.key).startsWith("dsp-fx-")) {
                    parameter(p.key);
                }
            }
            y += 26;
            if (!wide) {
                convolution();
            }
        } else if (tab == "engine") {
            section("AU", "音频处理", "Flick DSP  /  Rust", 66);
            choice("dsp-bypass");
            y += 16;
            section("Hz", "参考音高", "EXPERIMENTAL", 66);
            choice("dsp-432");
            y += 16;
            column();
            if (rows.contains("audio-exclusive")) {
                section("OUT", "独占输出", "WASAPI", 96);
                choice("audio-exclusive");
                if (draw) {
                    c.text("其他应用可能无法发声", x + 16, y - 5, 12, inner, "regular", c.muted);
                }
                y += 46;
            }
            section("DF", "恢复调音默认值", "RESET", touch + 24);
            if (model.confirmTuningReset) {
                button({x + 16, y + 10, inner * .45, touch}, "取消", "settings:tuning-cancel", false);
                button({x + 16 + inner * .48, y + 10, inner * .52, touch}, "确认清除",
                       "settings:tuning-confirm", true);
            } else {
                button({x + 16, y + 10, inner, touch}, "重置全部音效与曲线", "settings:tuning-reset", false);
            }
            y += touch + 40;

        } else {
            volume();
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
