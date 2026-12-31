#include "gui/CardView.h"

#include "gui/Look.h"

#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace ms::gui {

using ms::core::CardProperty;
using ms::core::CardSource;
using ms::core::CardValue;

namespace {

// The wheel scrolls the card; it does not change a unit on the way past.
class QuietCombo : public QComboBox
{
public:
    QuietCombo()
    {
        setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        setMinimumContentsLength(5);
        setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    }
    // As wide as its longest entry where there is room.
    QSize sizeHint() const override
    {
        QSize s = QComboBox::sizeHint();
        int widest = 0, least = fontMetrics().horizontalAdvance(QStringLiteral("XXXXX"));
        for (int i = 0; i < count(); ++i)
            widest = qMax(widest, fontMetrics().horizontalAdvance(itemText(i)));
        s.rwidth() += qMax(0, widest - least);
        return s;
    }

protected:
    void wheelEvent(QWheelEvent *e) override { e->ignore(); }
};

// Scrolls up and down only: never narrower than what it holds.
class CardScroll : public QScrollArea
{
public:
    QSize minimumSizeHint() const override
    {
        QSize s = QScrollArea::minimumSizeHint();
        if (widget())
            s.setWidth(widget()->minimumSizeHint().width() + verticalScrollBar()->sizeHint().width());
        return s;
    }
};

const char *kCurves = QT_TRANSLATE_NOOP("ms::gui::CardView", "Curves");

QString num(double v) { return QString::number(v, 'g', 8); }

QComboBox *kinds()
{
    auto *c = new QuietCombo;
    c->addItem(QString(), QString());
    c->addItem(CardView::tr("Measured"), QStringLiteral("measured"));
    c->addItem(CardView::tr("Datasheet"), QStringLiteral("datasheet"));
    c->addItem(CardView::tr("Handbook"), QStringLiteral("handbook"));
    c->addItem(CardView::tr("Note"), QStringLiteral("note"));
    c->setToolTip(CardView::tr("Where the value comes from"));
    return c;
}

void showSource(QComboBox *kind, QLineEdit *from, const CardSource &s)
{
    const int i = kind->findData(s.kind);
    // A kind somebody else wrote is a note here, with its word kept.
    kind->setCurrentIndex(i >= 0 ? i : kind->findData(QStringLiteral("note")));
    from->setText(i >= 0 ? s.text : s.text.isEmpty() ? s.kind : s.kind + "; " + s.text);
    from->setCursorPosition(0);
    from->setToolTip(from->text());
}

CardSource sourceOf(const QComboBox *kind, const QLineEdit *from)
{
    CardSource s{kind->currentData().toString(), from->text().trimmed()};
    if (s.kind.isEmpty() && !s.text.isEmpty())
        s.kind = QStringLiteral("note");
    return s;
}

} // namespace

CardView::CardView(QWidget *parent)
    : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(6, 4, 6, 0);
    v->setSpacing(6);

    auto *bar = new QHBoxLayout;
    const auto button = [&](const QString &text, const char *name, const QString &tip, void (CardView::*wanted)()) {
        auto *b = new QPushButton(text);
        b->setObjectName(QLatin1String(name));
        b->setToolTip(tip);
        connect(b, &QPushButton::clicked, this, wanted);
        bar->addWidget(b);
        return b;
    };
    button(tr("New"), "newCard", tr("Start an empty card"), &CardView::newWanted);
    button(tr("Open card..."), "openCard", tr("Go on with a FreeCAD material card"), &CardView::openWanted);
    m_take = button(tr("Take from this test..."), "takeFromTest", {}, &CardView::takeWanted);
    button(tr("Density by weighing..."), "weigh", tr("Weigh the piece in air and in water"), &CardView::weighWanted);
    bar->addStretch(1);
    button(tr("Save card..."), "saveCard", tr("Write the card for FreeCAD, GridForge and CalculiX"),
           &CardView::saveWanted);
    v->addLayout(bar);

    m_ready = new QLabel;
    m_ready->setObjectName(QStringLiteral("cardReady"));
    m_ready->setWordWrap(true);
    m_said = new QLabel;
    m_said->setObjectName(QStringLiteral("cardSaid"));
    m_said->setWordWrap(true);
    v->addWidget(m_ready);
    v->addWidget(m_said);

    auto *page = new QWidget;
    auto *grid = new QGridLayout(page);
    grid->setContentsMargins(0, 0, 8, 12);
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(4);
    grid->setColumnStretch(0, 2);
    grid->setColumnStretch(1, 2);
    grid->setColumnStretch(4, 5);
    int line = 0;
    for (const CardProperty &p : ms::core::cardProperties())
        if (!m_groups.contains(p.group))
            m_groups << p.group;
    // The curves come before what is only words about the material.
    const QString curves = tr(kCurves), about = m_groups.takeLast();
    for (const QString &g : m_groups)
        addGroup(grid, line, g);
    m_groups << curves << about;
    auto *file = new QPushButton(tr("Read from a file..."));
    file->setObjectName(QStringLiteral("curveFile"));
    file->setToolTip(tr("Two columns, or a CalculiX *PLASTIC block"));
    connect(file, &QPushButton::clicked, this, &CardView::curveFileWanted);
    addCurve(grid, line, curves, tr("Plastic curve"),
             tr("True stress (MPa) and plastic strain, a row for each point:\n355, 0\n510, 0.15"), &m_plastic,
             &m_plasticKind, &m_plasticFrom, file);
    addCurve(grid, line, curves, tr("Stiffness by temperature"),
             tr("Temperature (°C), stiffness (GPa), Poisson's ratio if it changes:\n20, 210\n500, 150"), &m_elastic,
             &m_elasticKind, &m_elasticFrom, nullptr);
    addGroup(grid, line, about);
    grid->setRowStretch(line, 1);

    m_scroll = new CardScroll;
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setObjectName(QStringLiteral("cardScroll"));
    m_scroll->setWidget(page);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    v->addWidget(m_scroll, 1);

    setCard({});
}

void CardView::addGroup(QGridLayout *grid, int &line, const QString &group)
{
    auto *head = new QLabel(group);
    QFont f = head->font();
    f.setBold(true);
    f.setPointSizeF(f.pointSizeF() * 1.1);
    head->setFont(f);
    head->setContentsMargins(0, 10, 0, 2);
    grid->addWidget(head, line++, 0, 1, 5);
    m_heads[group] = head;

    for (const CardProperty &p : ms::core::cardProperties()) {
        if (p.group != group)
            continue;
        Row r;
        r.property = &p;
        auto *label = new QLabel(p.label);
        r.value = new QLineEdit;
        r.value->setObjectName("card" + p.key);
        r.value->setMinimumWidth(60);
        label->setWordWrap(true);
        label->setBuddy(r.value);
        grid->addWidget(label, line, 0);
        if (p.text) {
            grid->addWidget(r.value, line, 1, 1, 4);
        } else {
            grid->addWidget(r.value, line, 1);
            if (p.units.size() > 1) {
                r.unit = new QuietCombo;
                for (const auto &u : p.units)
                    r.unit->addItem(u.name, u.name);
                r.unit->setObjectName("card" + p.key + "Unit");
                grid->addWidget(r.unit, line, 2);
            } else if (!p.units.empty()) {
                grid->addWidget(new QLabel(p.units.front().name), line, 2);
            }
            r.kind = kinds();
            r.kind->setObjectName("card" + p.key + "Kind");
            r.from = new QLineEdit;
            r.from->setObjectName("card" + p.key + "From");
            r.from->setPlaceholderText(tr("source"));
            r.from->setMinimumWidth(60);
            grid->addWidget(r.kind, line, 3);
            grid->addWidget(r.from, line, 4);
        }
        ++line;
        m_rows.push_back(r);
        const std::size_t i = m_rows.size() - 1;
        connect(r.value, &QLineEdit::textEdited, this, [this, i] {
            // Typed over, a measured value is not that measurement any more.
            const Row &row = m_rows[i];
            if (row.kind && row.kind->currentData().toString() == "measured") {
                const bool was = m_showing;
                m_showing = true;
                showSource(row.kind, row.from, {});
                m_showing = was;
            }
            read(row);
        });
        connect(r.value, &QLineEdit::editingFinished, this, [this] { showSaid(); });
        if (r.unit)
            connect(r.unit, &QComboBox::currentIndexChanged, this, [this, i] { read(m_rows[i]); showSaid(); });
        if (r.kind) {
            connect(r.kind, &QComboBox::currentIndexChanged, this, [this, i] { read(m_rows[i]); });
            connect(r.from, &QLineEdit::textEdited, this, [this, i] { read(m_rows[i]); });
        }
    }
}

void CardView::addCurve(QGridLayout *grid, int &line, const QString &group, const QString &label,
                        const QString &hint, QPlainTextEdit **edit, QComboBox **kind, QLineEdit **from,
                        QWidget *extra)
{
    if (!m_heads.count(group)) {
        auto *head = new QLabel(group);
        QFont f = head->font();
        f.setBold(true);
        f.setPointSizeF(f.pointSizeF() * 1.1);
        head->setFont(f);
        head->setContentsMargins(0, 10, 0, 2);
        grid->addWidget(head, line++, 0, 1, 5);
        m_heads[group] = head;
    }
    auto *name = new QLabel(label);
    name->setWordWrap(true);
    *edit = new QPlainTextEdit;
    (*edit)->setPlaceholderText(hint);
    (*edit)->setFixedHeight((*edit)->fontMetrics().lineSpacing() * 7);
    (*edit)->setTabChangesFocus(true);
    name->setBuddy(*edit);
    *kind = kinds();
    *from = new QLineEdit;
    (*from)->setPlaceholderText(tr("source"));
    grid->addWidget(name, line, 0, Qt::AlignTop);
    grid->addWidget(*edit, line, 1, 1, 2);
    grid->addWidget(*kind, line, 3, Qt::AlignTop);
    auto *side = new QWidget;
    auto *sv = new QVBoxLayout(side);
    sv->setContentsMargins(0, 0, 0, 0);
    sv->addWidget(*from);
    if (extra)
        sv->addWidget(extra, 0, Qt::AlignLeft);
    sv->addStretch(1);
    grid->addWidget(side, line, 4);
    ++line;
    QComboBox *k = *kind;
    QLineEdit *fr = *from;
    connect(*edit, &QPlainTextEdit::textChanged, this, [this, k, fr] {
        if (m_showing)
            return;
        if (k->currentData().toString() == "measured") {
            m_showing = true;
            showSource(k, fr, {});
            m_showing = false;
        }
        readCurves();
    });
    connect(*kind, &QComboBox::currentIndexChanged, this, [this] { readCurves(); });
    connect(*from, &QLineEdit::textEdited, this, [this] { readCurves(); });
}

void CardView::read(const Row &row)
{
    if (m_showing)
        return;
    const CardProperty &p = *row.property;
    const QString text = row.value->text();
    const CardSource source = row.kind ? sourceOf(row.kind, row.from) : CardSource{};
    const auto was = m_card.values.find(p.key);
    if (was != m_card.values.end() && !was->second.understood && was->second.value == text) {
        was->second.source = source;  // only its source was changed
        emit edited();
        return;
    }
    const QString unit = row.unit ? row.unit->currentData().toString() : QString();
    const QString why = ms::core::setCardValue(m_card, p.key, text, unit, source);
    if (why.isEmpty()) {
        m_problems.erase(p.key);
        setWanted(row.value, false);
        showSaid();
    } else {
        m_card.values.erase(p.key);  // what stands there is not what was there
        m_problems[p.key] = why;
        setWanted(row.value, true);
    }
    emit edited();
}

void CardView::readCurves()
{
    if (m_showing)
        return;
    const QString curve = tr("Plastic curve"), stiffness = tr("Stiffness by temperature");
    m_problems.erase(curve);
    m_problems.erase(stiffness);

    const QString text = m_plastic->toPlainText();
    if (text.trimmed().isEmpty()) {
        m_card.plastic = {};
    } else {
        ms::core::Hardening h = ms::core::parsePlastic(text);
        if (!h.error.isEmpty())
            m_problems[curve] = tr("%1: %2").arg(curve, h.error);
        else if (ms::core::yieldPoints(h) == ms::core::yieldPoints(m_card.plastic))
            h = m_card.plastic;  // the same curve keeps how it was made
        h.error.clear();
        m_card.plastic = h;
    }
    m_card.plasticSource = sourceOf(m_plasticKind, m_plasticFrom);

    const ms::core::ElasticRows e = ms::core::parseElastic(m_elastic->toPlainText());
    if (!e.error.isEmpty())
        m_problems[stiffness] = tr("%1: %2").arg(stiffness, e.error);
    m_card.elastic = e.rows;
    m_card.elasticSource = sourceOf(m_elasticKind, m_elasticFrom);

    setWanted(m_plastic, m_problems.count(curve));
    setWanted(m_elastic, m_problems.count(stiffness));
    showSaid();
    emit edited();
}

void CardView::show(const Row &row)
{
    const auto it = m_card.values.find(row.property->key);
    const CardValue v = it == m_card.values.end() ? CardValue{} : it->second;
    row.value->setText(v.value);
    row.value->setCursorPosition(0);
    if (row.unit) {
        const int i = row.unit->findData(v.unit);
        row.unit->setCurrentIndex(i >= 0 ? i : 0);
    }
    if (row.kind)
        showSource(row.kind, row.from, v.source);
    setWanted(row.value, false);
}

void CardView::setCard(const ms::core::MaterialCard &card)
{
    m_showing = true;
    m_card = card;
    m_problems.clear();
    for (const Row &r : m_rows)
        show(r);
    m_plastic->setPlainText(ms::core::yieldPoints(m_card.plastic).join('\n'));
    showSource(m_plasticKind, m_plasticFrom, m_card.plasticSource);
    QStringList rows;
    for (const auto &e : m_card.elastic)
        rows << num(e.kelvin - 273.15) + ", " + num(e.youngsModulus * 1e-9)
                    + (e.poissonRatio ? ", " + num(*e.poissonRatio) : QString());
    m_elastic->setPlainText(rows.join('\n'));
    showSource(m_elasticKind, m_elasticFrom, m_card.elasticSource);
    setWanted(m_plastic, false);
    setWanted(m_elastic, false);
    m_showing = false;
    showSaid();
    emit edited();
}

bool CardView::isEmpty() const
{
    return m_card.values.empty() && m_card.plastic.points.empty() && m_card.elastic.empty() && m_problems.empty();
}

QString CardView::problem() const { return m_problems.empty() ? QString() : m_problems.begin()->second; }

void CardView::showSaid()
{
    m_ready->setText(ms::core::cardReadiness(m_card));
    QStringList said;
    for (const auto &[key, why] : m_problems)
        said << why + ".";
    const bool bad = !said.isEmpty();
    said << ms::core::cardDoubts(m_card);
    for (const Row &r : m_rows) {
        const auto it = m_card.values.find(r.property->key);
        if (it != m_card.values.end() && !it->second.understood)
            said << tr("%1: \"%2\" is not understood here; it stays on the card as it is.")
                        .arg(r.property->label, it->second.value);
    }
    m_said->setText(said.join('\n'));
    m_said->setVisible(!said.isEmpty());
    m_said->setStyleSheet(QStringLiteral("QLabel#cardSaid { color: %1; font-weight: 600; }")
                              .arg(toneColor(bad ? Tone::Problem : Tone::Warning).name()));
}

void CardView::showGroup(const QString &group)
{
    const auto it = m_heads.find(group);
    QWidget *head = it == m_heads.end() ? nullptr : it->second;
    // Once the page has its size, if it was not shown before.
    QTimer::singleShot(0, this, [this, head] { m_scroll->verticalScrollBar()->setValue(head ? head->y() : 0); });
}

void CardView::setCanTake(bool can, const QString &why)
{
    m_take->setEnabled(can);
    m_take->setToolTip(why);
}

std::vector<std::pair<QString, int>> CardView::groups() const
{
    std::vector<std::pair<QString, int>> out;
    for (const QString &g : m_groups) {
        int n = 0;
        for (const Row &r : m_rows)
            n += r.property->group == g && m_card.values.count(r.property->key);
        if (g == tr(kCurves))
            n = !m_card.plastic.points.empty() + !m_card.elastic.empty();
        out.emplace_back(g, n);
    }
    return out;
}

} // namespace ms::gui
