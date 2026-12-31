#include "gui/DmtaView.h"

#include "gui/ChartExport.h"
#include "gui/Look.h"

#include <QComboBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QVTKOpenGLNativeWidget.h>

#include <vtkAxis.h>
#include <vtkChartLegend.h>
#include <vtkChartMatrix.h>
#include <vtkChartXY.h>
#include <vtkContextScene.h>
#include <vtkContextView.h>
#include <vtkDoubleArray.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkNew.h>
#include <vtkPen.h>
#include <vtkPlot.h>
#include <vtkPlotPoints.h>
#include <vtkTable.h>

#include <algorithm>
#include <cmath>

namespace ms::gui {

namespace {

std::optional<double> number(const QLineEdit *e)
{
    bool ok = false;
    const double v = e->text().trimmed().replace(',', '.').toDouble(&ok);
    return ok && std::isfinite(v) ? std::optional(v) : std::nullopt;
}

struct Color {
    unsigned char r, g, b;
};
const Color kStorage{226, 92, 29}, kLoss{26, 95, 180}, kTan{120, 60, 160}, kTangent{150, 150, 150};

vtkPlot *draw(vtkChartXY *chart, int kind, const std::vector<std::pair<double, double>> &points, const QString &label,
              Color c, float width)
{
    vtkNew<vtkTable> t;
    vtkNew<vtkDoubleArray> x, y;
    x->SetName("Temperature");
    y->SetName(label.toUtf8().constData());
    for (const auto &[a, b] : points) {
        x->InsertNextValue(a);
        y->InsertNextValue(b);
    }
    t->AddColumn(x);
    t->AddColumn(y);
    vtkPlot *p = chart->AddPlot(kind);
    p->SetInputData(t, 0, 1);
    p->SetColor(c.r, c.g, c.b, 255);
    p->SetWidth(width);
    p->SetLabel(label.toStdString());
    return p;
}

} // namespace

DmtaView::DmtaView(QWidget *parent)
    : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    m_chart = new QVTKOpenGLNativeWidget;
    m_chart->setObjectName(QStringLiteral("dmtaChart"));
    m_chart->setMinimumHeight(200);
    vtkNew<vtkGenericOpenGLRenderWindow> window;
    m_chart->setRenderWindow(window);
    m_view = vtkSmartPointer<vtkContextView>::New();
    m_view->SetRenderWindow(window);
    // Two charts over one temperature: moduli above, tan delta below.
    vtkNew<vtkChartMatrix> both;
    both->SetSize(vtkVector2i(1, 2));
    both->SetGutter(vtkVector2f(0, 45));
    m_damping = vtkChartXY::SafeDownCast(both->GetChart(vtkVector2i(0, 0)));
    m_moduli = vtkChartXY::SafeDownCast(both->GetChart(vtkVector2i(0, 1)));
    m_view->GetScene()->AddItem(both);
    for (vtkChartXY *c : {m_moduli.Get(), m_damping.Get()}) {
        c->SetShowLegend(true);
        c->GetLegend()->SetHorizontalAlignment(vtkChartLegend::LEFT);
        c->GetLegend()->SetVerticalAlignment(c == m_moduli.Get() ? vtkChartLegend::BOTTOM : vtkChartLegend::TOP);
        c->GetAxis(vtkAxis::BOTTOM)->SetTitle("Temperature (\xC2\xB0"
                                              "C)");
    }
    m_moduli->GetAxis(vtkAxis::LEFT)->SetLogScale(true);
    m_damping->GetAxis(vtkAxis::LEFT)->SetTitle("tan delta");
    v->addWidget(m_chart, 1);

    m_empty = new QLabel(tr("No DMTA test yet. Open the text or CSV export of your instrument: storage and loss "
                            "modulus, or tan delta, against temperature.\n\nOne file for each temperature or "
                            "frequency? Choose them all at once."));
    m_empty->setObjectName(QStringLiteral("dmtaEmpty"));
    m_empty->setWordWrap(true);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setFixedWidth(460);
    QFont big = m_empty->font();
    big.setPointSizeF(big.pointSizeF() * 1.25);
    m_empty->setFont(big);
    auto *over = new QHBoxLayout(m_chart);
    over->addWidget(m_empty, 0, Qt::AlignCenter);

    m_inputs = new QWidget;
    m_form = new QFormLayout(m_inputs);
    auto *open = new QPushButton(tr("Open DMTA test..."));
    open->setObjectName(QStringLiteral("dmtaOpen"));
    connect(open, &QPushButton::clicked, this, &DmtaView::openWanted);
    m_form->addRow(open);
    m_file = new QLabel;
    m_file->setObjectName(QStringLiteral("dmtaFile"));
    m_file->setWordWrap(true);
    m_form->addRow(tr("File"), m_file);
    const auto units = [&](const QString &label, const char *name, const QStringList &shown, const QStringList &data) {
        auto *c = new QComboBox;
        c->setObjectName(QLatin1String(name));
        c->addItem(tr("Choose..."), QString());
        for (int i = 0; i < shown.size(); ++i)
            c->addItem(shown[i], data[i]);
        m_form->addRow(label, c);
        connect(c, &QComboBox::currentIndexChanged, this, [this] {
            if (m_showing)
                return;
            read();
            emit changed();
        });
        return c;
    };
    m_temperatureUnit = units(tr("Temperature unit"), "dmtaTemperatureUnit", {"°C", "K", "°F"}, {"C", "K", "F"});
    m_modulusUnit = units(tr("Modulus unit"), "dmtaModulusUnit", {"MPa", "GPa", "kPa", "Pa"}, {"MPa", "GPa", "kPa", "Pa"});
    m_frequencyUnit = units(tr("Frequency unit"), "dmtaFrequencyUnit", {"Hz", "rad/s"}, {"Hz", "rad/s"});
    m_sample = new QComboBox;
    m_sample->setObjectName(QStringLiteral("dmtaSample"));
    m_form->addRow(tr("Sample"), m_sample);
    m_frequency = new QComboBox;
    m_frequency->setObjectName(QStringLiteral("dmtaFrequency"));
    m_form->addRow(tr("Frequency"), m_frequency);
    for (QComboBox *c : {m_sample, m_frequency}) {
        c->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        c->setMinimumContentsLength(8);
    }
    m_at = new QLineEdit(QStringLiteral("23"));
    m_at->setObjectName(QStringLiteral("dmtaAt"));
    m_form->addRow(tr("Values at (°C)"), m_at);
    m_from = new QLineEdit;
    m_from->setObjectName(QStringLiteral("dmtaFrom"));
    m_from->setPlaceholderText(tr("the start"));
    m_form->addRow(tr("Transition from (°C)"), m_from);
    m_to = new QLineEdit;
    m_to->setObjectName(QStringLiteral("dmtaTo"));
    m_to->setPlaceholderText(tr("the end"));
    m_form->addRow(tr("Transition to (°C)"), m_to);
    m_said = new QLabel;
    m_said->setObjectName(QStringLiteral("dmtaSaid"));
    m_said->setWordWrap(true);
    m_form->addRow(m_said);
    connect(m_sample, &QComboBox::currentIndexChanged, this, [this] {
        if (m_showing)
            return;
        showSample();
        emit changed();
    });
    connect(m_frequency, &QComboBox::currentIndexChanged, this, [this] {
        if (m_showing)
            return;
        analyse();
        emit changed();
    });
    for (QLineEdit *e : {m_at, m_from, m_to})
        connect(e, &QLineEdit::editingFinished, this, [this] {
            if (!ready())
                return;
            analyse();
            emit changed();
        });

    m_results = new QTableWidget(0, 4);
    m_results->setObjectName(QStringLiteral("dmtaResults"));
    m_results->setHorizontalHeaderLabels({tr("Result"), tr("Value"), tr("Unit"), tr("How, or why not")});
    m_results->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    m_results->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_results->verticalHeader()->setVisible(false);
    m_results->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_results->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_results->setFrameShape(QFrame::NoFrame);

    showSample();
}

QString DmtaView::open(const QStringList &paths)
{
    const QScopedValueRollback<bool> showing(m_showing, true);
    // A new file says its own units; what was chosen for another is not
    // carried over.
    const QStringList before = m_paths, needed = m_needed;
    const auto had = m_dmta;
    std::vector<int> chosen;
    const std::vector<QComboBox *> units{m_temperatureUnit, m_modulusUnit, m_frequencyUnit};
    for (QComboBox *c : units) {
        chosen.push_back(c->currentIndex());
        c->setCurrentIndex(0);
    }
    m_paths = paths;
    m_needed.clear();
    m_from->clear();
    m_to->clear();
    const QString problem = read();
    if (!problem.isEmpty()) {
        m_paths = before;
        m_needed = needed;
        m_dmta = had;
        for (std::size_t i = 0; i < units.size(); ++i)
            units[i]->setCurrentIndex(chosen[i]);
        showSample();
    }
    emit changed();
    return problem;
}

QString DmtaView::read()
{
    const QScopedValueRollback<bool> showing(m_showing, true);
    const ms::core::DmtaOrError r = ms::core::readDmta(
        m_paths, {m_temperatureUnit->currentData().toString(), m_modulusUnit->currentData().toString(),
                  m_frequencyUnit->currentData().toString()});
    m_dmta = r.dmta;
    if (!r.dmta && r.unitsNeeded.isEmpty())
        return r.error;
    // A unit once asked for stays there to be changed.
    for (const QString &u : r.unitsNeeded)
        if (!m_needed.contains(u) || m_needed.isEmpty())
            m_needed << u;
    m_sample->clear();
    if (m_dmta)
        for (std::size_t i = 0; i < m_dmta->samples.size(); ++i) {
            const QString &n = m_dmta->samples[i].name;
            m_sample->addItem(n.isEmpty() ? tr("Sample %1").arg(i + 1) : n);
        }
    showSample();
    return {};
}

const ms::core::DmtaSample &DmtaView::sample() const
{
    return m_dmta->samples[std::clamp(m_sample->currentIndex(), 0, int(m_dmta->samples.size()) - 1)];
}

double DmtaView::at() const { return number(m_at).value_or(23.0); }

void DmtaView::showSample()
{
    const QScopedValueRollback<bool> showing(m_showing, true);
    m_frequency->clear();
    if (ready()) {
        const auto usual = ms::core::dmtaUsualFrequency(sample());
        for (double f : ms::core::dmtaFrequencies(sample())) {
            m_frequency->addItem(ms::core::dmtaFrequencyText(f), f);
            if (usual && f == *usual)
                m_frequency->setCurrentIndex(m_frequency->count() - 1);
        }
        if (!usual)
            m_frequency->addItem(ms::core::dmtaFrequencyText(std::nullopt));
    }
    const auto row = [&](QWidget *field, bool shown) { m_form->setRowVisible(field, shown); };
    row(m_file, !m_paths.isEmpty());
    row(m_temperatureUnit, m_needed.contains("temperature"));
    row(m_modulusUnit, m_needed.contains("modulus"));
    row(m_frequencyUnit, m_needed.contains("frequency"));
    row(m_sample, ready() && m_dmta->samples.size() > 1);
    for (QWidget *w : std::initializer_list<QWidget *>{m_frequency, m_at, m_from, m_to})
        row(w, ready());
    for (QComboBox *c : {m_temperatureUnit, m_modulusUnit, m_frequencyUnit})
        setWanted(c, !ready() && m_form->isRowVisible(c) && c->currentIndex() == 0);
    m_file->setText(fileName());
    analyse();
}

void DmtaView::analyse()
{
    m_result = {};
    if (ready()) {
        const QVariant f = m_frequency->currentData();
        ms::analysis::TemperatureRange between;
        const auto from = number(m_from), to = number(m_to);
        if (from || to)
            between = std::pair{from.value_or(-300), to.value_or(2000)};
        const auto &s = sample();
        double lo = 1e9, hi = -1e9;
        for (const auto &p : s.points) {
            lo = std::min(lo, p.temperature);
            hi = std::max(hi, p.temperature);
        }
        if (between)
            between = std::pair{std::max(between->first, std::floor(lo)), std::min(between->second, std::ceil(hi))};
        m_result = ms::core::analyseDmta(s, f.isValid() ? std::optional(f.toDouble()) : std::nullopt, between);
    }
    m_said->setText(notes().join("\n\n"));
    m_form->setRowVisible(m_said, !m_said->text().isEmpty());
    m_empty->setVisible(!ready());
    showResults();
    showChart();
}

QStringList DmtaView::notes() const
{
    QStringList n;
    if (ready())
        for (QString s : m_dmta->notes + m_result.notes) {
            s[0] = s[0].toUpper();
            n << s + ".";
        }
    return n;
}

std::vector<ms::core::DmtaLine> DmtaView::lines() const
{
    return ready() ? ms::core::dmtaLines(sample(), m_result, at()) : std::vector<ms::core::DmtaLine>{};
}

QString DmtaView::fileName() const
{
    if (m_paths.isEmpty())
        return {};
    const QString one = QFileInfo(m_paths[0]).fileName();
    return m_paths.size() == 1 ? one : tr("%1 and %2 more").arg(one).arg(m_paths.size() - 1);
}

QString DmtaView::baseName() const
{
    return m_paths.isEmpty() ? QStringLiteral("dmta") : QFileInfo(m_paths[0]).completeBaseName();
}

QString DmtaView::next() const
{
    if (m_paths.isEmpty())
        return tr("Next: Open a DMTA test (File > Open DMTA test).");
    if (!ready()) {
        for (const auto &[need, c, words] :
             {std::tuple{"temperature", m_temperatureUnit, tr("temperature")}, std::tuple{"modulus", m_modulusUnit, tr("modulus")},
              std::tuple{"frequency", m_frequencyUnit, tr("frequency")}})
            if (m_needed.contains(need) && c->currentIndex() == 0)
                return tr("Next: Choose the unit of the %1; the file does not say.").arg(words);
        return tr("Next: Choose the units the file does not say.");
    }
    if (const auto &g = m_result.transition.inflection; g.temperature)
        return tr("Glass transition %1 °C. Card > Take from this test puts it, the stiffness by temperature and the damping on the card.")
            .arg(QString::number(*g.temperature, 'f', 1));
    return tr("Card > Take from this test puts what was measured on the card.");
}

ms::core::TakenFromTest DmtaView::taken(std::optional<double> poisson) const
{
    return ready() ? ms::core::takeFromDmta(*m_dmta, sample(), m_result, at(), poisson) : ms::core::TakenFromTest{};
}

QString DmtaView::csv(const ms::core::CsvFormat &format) const
{
    return ready() ? ms::core::dmtaCsv(*m_dmta, sample(), m_result, at(), format) : QString();
}

QString DmtaView::reportHtml(const QString &chartSrc) const
{
    return ready() ? ms::core::dmtaReportHtml(*m_dmta, sample(), m_result, at(), chartSrc) : QString();
}

QByteArray DmtaView::chartSvg(QString *error) const { return ms::gui::chartSvg(m_chart->renderWindow(), error); }

void DmtaView::showResults()
{
    m_results->setRowCount(0);
    for (const ms::core::DmtaLine &l : lines()) {
        const int r = m_results->rowCount();
        m_results->insertRow(r);
        const QString cells[] = {l.name, l.value.isEmpty() ? tr("not determined") : l.value, l.value.isEmpty() ? QString() : l.unit, l.how};
        for (int c = 0; c < 4; ++c) {
            auto *i = new QTableWidgetItem(cells[c]);
            i->setToolTip(cells[c]);
            m_results->setItem(r, c, i);
        }
    }
    for (int c = 0; c < 3; ++c)
        m_results->resizeColumnToContents(c);
}

void DmtaView::showChart()
{
    m_moduli->ClearPlots();
    m_damping->ClearPlots();
    const auto &p = m_result.curve.points;
    if (p.empty()) {
        if (m_chart->isVisible())
            m_chart->renderWindow()->Render();
        return;
    }
    const bool shear = sample().shear;
    const QString m = shear ? "G" : "E";
    std::vector<std::pair<double, double>> storage, loss, tan;
    double least = 1e300, most = 0, top = 0;
    for (const auto &q : p) {
        storage.push_back({q.temperature, q.storage * 1e-6});
        most = std::max(most, q.storage * 1e-6);
        least = std::min(least, q.storage * 1e-6);
        if (q.loss > 0) {
            loss.push_back({q.temperature, q.loss * 1e-6});
            least = std::min(least, q.loss * 1e-6);
        }
        tan.push_back({q.temperature, q.loss / q.storage});
        top = std::max(top, q.loss / q.storage);
    }
    // A few points are seen as points; many are a curve.
    const bool few = p.size() < 40;
    const auto curve = [&](vtkChartXY *c, const auto &points, const QString &label, Color color) {
        draw(c, vtkChart::LINE, points, label, color, 2);
        if (few) {
            auto *dots = vtkPlotPoints::SafeDownCast(draw(c, vtkChart::POINTS, points, label, color, 1));
            dots->SetMarkerStyle(vtkPlotPoints::CIRCLE);
            dots->SetMarkerSize(7);
            dots->LegendVisibilityOff();
        }
    };
    curve(m_moduli, storage, m + "' storage modulus", kStorage);
    curve(m_moduli, loss, m + "'' loss modulus", kLoss);
    curve(m_damping, tan, "tan delta", kTan);
    const auto mark = [&](vtkChartXY *c, const ms::analysis::Reading &r, double y, const QString &label, Color color, int style) {
        if (!r.temperature)
            return;
        auto *q = vtkPlotPoints::SafeDownCast(
            draw(c, vtkChart::POINTS, {{*r.temperature, y}}, QString("%1 %2 °C").arg(label).arg(*r.temperature, 0, 'f', 1), color, 1));
        q->SetMarkerStyle(style);
        q->SetMarkerSize(11);
    };
    const auto &g = m_result.transition;
    const auto value = [&](const ms::analysis::Reading &r) {
        return r.temperature ? ms::analysis::dynamicAt(m_result.curve, *r.temperature) : std::nullopt;
    };
    if (const auto v = value(g.inflection))
        mark(m_moduli, g.inflection, v->storage * 1e-6, "Glass transition", {40, 40, 40}, vtkPlotPoints::CIRCLE);
    if (const auto v = value(g.onset))
        mark(m_moduli, g.onset, v->storage * 1e-6, "Onset", {40, 40, 40}, vtkPlotPoints::DIAMOND);
    if (const auto v = value(g.lossPeak))
        mark(m_moduli, g.lossPeak, v->loss * 1e-6, "Peak of " + m + "''", kLoss, vtkPlotPoints::CIRCLE);
    if (g.tanDeltaPeak.temperature)
        mark(m_damping, g.tanDeltaPeak, g.tanDeltaHeight, "Peak", kTan, vtkPlotPoints::CIRCLE);

    const double from = p.front().temperature, to = std::max(p.back().temperature, from + 1);
    for (vtkChartXY *c : {m_moduli.Get(), m_damping.Get()}) {
        c->GetAxis(vtkAxis::BOTTOM)->SetBehavior(vtkAxis::FIXED);
        c->GetAxis(vtkAxis::BOTTOM)->SetRange(from, to);
    }
    m_moduli->GetAxis(vtkAxis::LEFT)->SetTitle((m + "', " + m + "'' (MPa)").toStdString());
    m_moduli->GetAxis(vtkAxis::LEFT)->SetBehavior(vtkAxis::FIXED);
    m_moduli->GetAxis(vtkAxis::LEFT)->SetUnscaledRange(least / 1.5, most * 1.5);
    m_damping->GetAxis(vtkAxis::LEFT)->SetBehavior(vtkAxis::FIXED);
    m_damping->GetAxis(vtkAxis::LEFT)->SetRange(0, std::max(top * 1.1, 1e-3));
    if (m_chart->isVisible())
        m_chart->renderWindow()->Render();
}

} // namespace ms::gui
