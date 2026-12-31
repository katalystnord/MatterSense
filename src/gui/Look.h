#pragma once

// How MatterSense looks: Qt's Fusion style with the family's ember accent, the
// colors of messages by what they mean, and the icons. The accent and the
// icons are GridForge's (David, 2026-12-30: every Katalyst Nord program has
// the same accent, so they are seen to be one family). The programs share
// the look, never code.

#include <QColor>
#include <QIcon>
#include <QLabel>
#include <QProxyStyle>
#include <QString>

class QApplication;
class QPlainTextEdit;

namespace ms::gui {

// The accent: the line under a chosen tab, the outline of the field the
// next step is about, the curve.
inline const QColor ember{226, 92, 29};
// A chosen row or button: a light ember, read with dark text.
inline const QColor emberTint{249, 220, 205};

class LookStyle : public QProxyStyle
{
public:
    LookStyle();
    void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
                     const QWidget *widget = nullptr) const override;
    void drawComplexControl(ComplexControl control, const QStyleOptionComplex *option,
                            QPainter *painter, const QWidget *widget = nullptr) const override;
    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter,
                       const QWidget *widget = nullptr) const override;

private:
    static void outlineWanted(const QRect &rect, QPainter *painter, const QWidget *widget);
};

// The style and the window icon; once, before the first window.
void applyLook(QApplication &app);
// The selection's color, for a window and all in it.
void applyLook(QWidget *window);

// Outlines the field the next step is about, in ember. Drawn by the style,
// so the field otherwise looks as every other does.
void setWanted(QWidget *field, bool wanted);

// What a line in Messages means, and its color.
enum class Tone { Normal, Detail, Done, Warning, Problem };
QColor toneColor(Tone tone);
void appendLine(QPlainTextEdit *log, const QString &text, Tone tone);

// An icon of resources/icons by its file's name, without ".svg". Drawn here
// with Qt Svg, so it does not need Qt's icon engine plugin to be installed.
QIcon icon(const QString &name);
// The same with a round mark in its corner: the tree's done and missing.
QIcon marked(const QIcon &base, const QColor &mark);

// One line that never widens its window: cut short with an ellipsis where
// there is no room, whole in its tooltip. text() is always the whole text.
class HintLabel : public QLabel
{
public:
    explicit HintLabel(QWidget *parent = nullptr);
    void say(const QString &text);
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
};

} // namespace ms::gui
