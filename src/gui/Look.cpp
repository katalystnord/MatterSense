#include "gui/Look.h"

#include <QApplication>
#include <QFile>
#include <QPainter>
#include <QPalette>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QStyleFactory>
#include <QStyleOptionTab>
#include <QSvgRenderer>
#include <QTextCharFormat>
#include <QTextCursor>

namespace ms::gui {

LookStyle::LookStyle()
    : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion")))
{
}

void LookStyle::drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
                            const QWidget *widget) const
{
    QProxyStyle::drawControl(element, option, painter, widget);
    const auto *tab = element == CE_TabBarTabShape ? qstyleoption_cast<const QStyleOptionTab *>(option)
                                                   : nullptr;
    if (!tab || !(tab->state & State_Selected))
        return;
    // Along the edge that faces the page the tab opens.
    const bool below = tab->shape == QTabBar::RoundedSouth || tab->shape == QTabBar::TriangularSouth;
    QRect line = tab->rect.adjusted(1, 0, -1, 0);
    if (below)
        line.setHeight(3);
    else
        line.setTop(line.bottom() - 2);
    painter->fillRect(line, ember);
}

void LookStyle::drawComplexControl(ComplexControl control, const QStyleOptionComplex *option,
                                   QPainter *painter, const QWidget *widget) const
{
    QProxyStyle::drawComplexControl(control, option, painter, widget);
    if (control == CC_ComboBox)
        outlineWanted(option->rect, painter, widget);
}

void LookStyle::drawPrimitive(PrimitiveElement element, const QStyleOption *option,
                              QPainter *painter, const QWidget *widget) const
{
    QProxyStyle::drawPrimitive(element, option, painter, widget);
    // Not a list's own button: Fusion draws that into a picture it then uses
    // for every list of that size, and all of them would be outlined.
    if (element == PE_PanelLineEdit
        || (element == PE_PanelButtonCommand && qobject_cast<const QPushButton *>(widget)))
        outlineWanted(option->rect, painter, widget);
}

void LookStyle::outlineWanted(const QRect &rect, QPainter *painter, const QWidget *widget)
{
    if (!widget || !widget->property("wanted").toBool())
        return;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(QPen(ember, 2));
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(QRectF(rect).adjusted(1, 1, -1, -1), 2, 2);
    painter->restore();
}

void applyLook(QApplication &app)
{
    app.setStyle(new LookStyle);
    app.setWindowIcon(icon(QStringLiteral("mattersense")));
}

void applyLook(QWidget *window)
{
    // On the window, not the application: an application palette set whole
    // also replaces what the desktop gives labels, and they turned gray.
    QPalette p = window->palette();
    p.setColor(QPalette::Highlight, emberTint);
    p.setColor(QPalette::HighlightedText, p.color(QPalette::Active, QPalette::WindowText));
    window->setPalette(p);
}

void setWanted(QWidget *field, bool wanted)
{
    if (field->property("wanted").toBool() == wanted)
        return;
    field->setProperty("wanted", wanted);
    field->update();
}

QColor toneColor(Tone tone)
{
    switch (tone) {
    case Tone::Problem:
        return {190, 35, 35};
    case Tone::Warning:
        return {170, 110, 0};
    case Tone::Done:
        return {30, 125, 65};
    case Tone::Detail:
        return {118, 118, 118};
    case Tone::Normal:
        break;
    }
    return {};  // the text's own
}

void appendLine(QPlainTextEdit *log, const QString &text, Tone tone)
{
    QTextCharFormat format;
    const QColor c = toneColor(tone);
    format.setForeground(c.isValid() ? c : log->palette().color(QPalette::Text));
    if (tone == Tone::Problem)
        format.setFontWeight(QFont::DemiBold);
    QTextCursor end(log->document());
    end.movePosition(QTextCursor::End);
    if (!log->document()->isEmpty())
        end.insertBlock();
    end.insertText(text, format);
    log->verticalScrollBar()->setValue(log->verticalScrollBar()->maximum());
}

QIcon icon(const QString &name)
{
    QSvgRenderer svg(QStringLiteral(":/icons/%1.svg").arg(name));
    QIcon out;
    if (!svg.isValid())
        return out;
    svg.setAspectRatioMode(Qt::KeepAspectRatio);
    // The logo has a simpler drawing for the sizes where its pieces blur.
    QSvgRenderer small(QStringLiteral(":/icons/%1-small.svg").arg(name));
    small.setAspectRatioMode(Qt::KeepAspectRatio);
    for (int size : {16, 20, 24, 32, 48, 64, 128, 256}) {
        QPixmap p(size, size);
        p.fill(Qt::transparent);
        QPainter paint(&p);
        (size <= 20 && small.isValid() ? small : svg).render(&paint, QRectF(0, 0, size, size));
        paint.end();
        out.addPixmap(p);
        out.addPixmap(p, QIcon::Selected);  // as it is, not tinted by the selection
    }
    return out;
}

QIcon marked(const QIcon &base, const QColor &mark)
{
    QIcon out;
    for (int size : {16, 20, 24, 32, 48}) {
        QPixmap p = base.pixmap(QSize(size, size), 1.0);
        if (p.isNull())
            continue;
        QPainter paint(&p);
        paint.setRenderHint(QPainter::Antialiasing);
        const double r = size * 0.23;
        paint.setPen(QPen(Qt::white, size / 16.0));
        paint.setBrush(mark);
        paint.drawEllipse(QPointF(size - r - 0.5, size - r - 0.5), r, r);
        paint.end();
        out.addPixmap(p);
        out.addPixmap(p, QIcon::Selected);  // as it is, not tinted by the selection
    }
    return out;
}

HintLabel::HintLabel(QWidget *parent)
    : QLabel(parent)
{
    setTextFormat(Qt::PlainText);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
}

void HintLabel::say(const QString &text)
{
    setText(text);
    setToolTip(text);
}

QSize HintLabel::minimumSizeHint() const { return {120, fontMetrics().height() + 4}; }

void HintLabel::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setPen(palette().color(foregroundRole()));
    p.drawText(contentsRect(), Qt::AlignLeft | Qt::AlignVCenter,
               fontMetrics().elidedText(text(), Qt::ElideRight, contentsRect().width()));
}

} // namespace ms::gui
