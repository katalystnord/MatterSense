#include "gui/MainWindow.h"

#include "gui/CardView.h"

#include "core/ApplicationInfo.h"
#include "core/Methods.h"
#include "core/Record.h"
#include "core/Report.h"
#include "core/Annotations.h"
#include "core/Exports.h"
#include "gui/AnnotatedChart.h"
#include "gui/ChartExport.h"
#include "gui/DmtaView.h"

#include <QAction>
#include <QApplication>
#include <QBuffer>
#include <QComboBox>
#include <QRegularExpression>
#include <QUuid>
#include <QClipboard>
#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QPageSize>
#include <QPdfWriter>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QScopeGuard>
#include <QScrollArea>
#include <QScrollBar>
#include <QSplitter>
#include <QStandardItemModel>
#include <QStatusBar>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTextDocument>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QVTKOpenGLNativeWidget.h>

#include <vtkAxis.h>
#include <vtkChartLegend.h>
#include <vtkChartXY.h>
#include <vtkContextScene.h>
#include <vtkContextView.h>
#include <vtkDoubleArray.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkNew.h>
#include <vtkBrush.h>
#include <vtkPen.h>
#include <vtkPlot.h>
#include <vtkPlotArea.h>
#include <vtkPlotPoints.h>
#include <vtkTable.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace ms::gui {

using ms::core::Specimen;

namespace {

// Pages of which only the one shown asks for room: a stack asks for its
// largest page's, and a short page then scrolls over nothing.
class PageStack : public QStackedWidget
{
public:
    PageStack() { connect(this, &QStackedWidget::currentChanged, this, [this] { updateGeometry(); }); }
    QSize sizeHint() const override { return of(&QWidget::sizeHint, QStackedWidget::sizeHint()); }
    QSize minimumSizeHint() const override
    {
        return of(&QWidget::minimumSizeHint, QStackedWidget::minimumSizeHint());
    }
    // The scroll area asks this one when any page has a text that wraps.
    int heightForWidth(int width) const override
    {
        const QWidget *page = currentWidget();
        if (!page)
            return -1;
        return page->hasHeightForWidth() ? page->heightForWidth(width) : page->sizeHint().height();
    }

private:
    QSize of(QSize (QWidget::*hint)() const, QSize none) const
    {
        return currentWidget() ? (currentWidget()->*hint)() : none;
    }
};

// Scrolls up and down only, so it is never narrower than what it holds: how
// wide that is depends on the system's own text. One width for all its
// pages, whichever is shown and whichever of its rows.
class PanelScroll : public QScrollArea
{
public:
    void measure(QStackedWidget *pages)
    {
        for (int i = 0; i < pages->count(); ++i) {
            const QWidget *page = pages->widget(i);
            QList<std::pair<QFormLayout *, int>> hidden;
            for (QFormLayout *form : page->findChildren<QFormLayout *>())
                for (int row = 0; row < form->rowCount(); ++row)
                    if (!form->isRowVisible(row)) {
                        hidden.append({form, row});
                        form->setRowVisible(row, true);
                    }
            m_widest = qMax(m_widest, page->minimumSizeHint().width());
            for (const auto &[form, row] : hidden)
                form->setRowVisible(row, false);
        }
        updateGeometry();
    }
    QSize minimumSizeHint() const override
    {
        QSize s = QScrollArea::minimumSizeHint();
        const int now = widget() ? widget()->minimumSizeHint().width() : 0;
        s.setWidth(qMax(320, qMax(m_widest, now) + verticalScrollBar()->sizeHint().width()));
        return s;
    }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        const bool done = QScrollArea::eventFilter(o, e);
        if (o == widget() && e->type() == QEvent::LayoutRequest)
            updateGeometry();
        return done;
    }

private:
    int m_widest = 0;
};

bool s_nativeDialogs = true;

// The results table.
enum ResultColumn { ReportedColumn = 3, DifferenceColumn = 4, HowColumn = 5 };

const char *kProfileFile = "\x01profile-file";  // the "A profile file..." entry

std::optional<double> parsed(const QLineEdit *e, double toSi)
{
    QString t = e->text().trimmed();
    if (t.isEmpty())
        return std::nullopt;
    t.replace(',', '.');
    bool ok = false;
    const double v = t.toDouble(&ok);
    if (!ok)
        return std::nullopt;
    return v * toSi;
}

void showValue(QLineEdit *e, const std::optional<double> &si, double fromSi)
{
    e->setText(si ? QString::number(*si * fromSi, 'g', 10) : QString());
}

void select(QComboBox *c, const QString &data)
{
    const int i = c->findData(data);
    c->setCurrentIndex(i >= 0 ? i : 0);
}

// A unit in its list. A file may write one MatterSense reads but does not
// list ("sec" for s): it is added, or the first edit would lose it.
void selectUnit(QComboBox *c, const QString &unit, const QStringList &dimensions)
{
    if (!unit.isEmpty() && c->findData(unit) < 0)
        for (const QString &d : dimensions)
            if (ms::core::siFactor(unit, d)) {
                c->addItem(unit, unit);
                break;
            }
    select(c, unit);
}

QLabel *wrapped(const QString &text, const char *name)
{
    auto *l = new QLabel(text);
    l->setObjectName(QLatin1String(name));
    l->setWordWrap(true);
    l->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return l;
}

} // namespace

void MainWindow::setNativeDialogs(bool on) { s_nativeDialogs = on; }

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("%1 - %2")
                       .arg(ms::core::applicationName(), ms::core::applicationSubtitle()));
    {
        const ms::core::LoadedPreferences l = ms::core::loadPreferences();
        m_prefs = l.preferences;
        m_prefsProblem = l.problem;
    }

    applyLook(this);
    setDockOptions(QMainWindow::AnimatedDocks | QMainWindow::AllowTabbedDocks
                   | QMainWindow::GroupedDragging);
    setTabPosition(Qt::AllDockWidgetAreas, QTabWidget::North);

    // The one next step, in the status bar; what was just done shows over it
    // for a while (say()).
    m_next = new HintLabel(this);
    m_next->setObjectName(QStringLiteral("nextStep"));
    statusBar()->addWidget(m_next, 1);
    m_units = new QLabel(tr("strain in %, stress in MPa"));
    m_units->setObjectName(QStringLiteral("units"));
    statusBar()->addPermanentWidget(m_units);

    setCentralWidget(buildCenter());
    buildDocks();
    connectInputs();
    buildActions();

    resize(1400, 900);
    resizeDocks({findChild<QDockWidget *>(QStringLiteral("testDock")),
                 findChild<QDockWidget *>(QStringLiteral("propertiesDock"))},
                {400, 410}, Qt::Vertical);
    resizeDocks({findChild<QDockWidget *>(QStringLiteral("testDock"))}, {380}, Qt::Horizontal);
    resizeDocks({m_resultsDock}, {230}, Qt::Vertical);

    showSession();
    refresh();
}

void MainWindow::buildActions()
{
    QMenu *file = menuBar()->addMenu(tr("&File"));
    QAction *openDataAct = file->addAction(icon("pqOpen"), tr("Open &data..."), this,
                                           &MainWindow::openData);
    openDataAct->setShortcut(QKeySequence::Open);
    openDataAct->setIconText(tr("Open data..."));
    openDataAct->setToolTip(tr("Open a testing machine's export (Ctrl+O)"));
    QAction *openDmtaAct = file->addAction(icon("msDmta"), tr("Open D&MTA test..."), this, &MainWindow::openDmta);
    openDmtaAct->setToolTip(tr("Open a DMTA (DMA) test: storage and loss modulus against temperature"));
    QAction *openRecordAct = file->addAction(icon("pqRecentFile"), tr("Open &record..."), this,
                                             &MainWindow::openRecord);
    openRecordAct->setToolTip(tr("Open a test saved as a MatterSense record"));
    file->addSeparator();
    m_saveRecord = file->addAction(icon("pqSave"), tr("&Save record..."), this, &MainWindow::saveRecord);
    m_saveRecord->setShortcut(QKeySequence::Save);
    m_saveRecord->setToolTip(tr("Save the test as a record: the machine's file untouched, what was "
                                "entered, and the results (Ctrl+S)"));
    m_exportReport = file->addAction(icon("msReport"), tr("&Export report..."), this,
                                     &MainWindow::exportReport);
    m_exportReport->setShortcut(QKeySequence(tr("Ctrl+E")));
    m_exportReport->setToolTip(tr("Write the report as PDF or HTML (Ctrl+E)"));
    m_methods = file->addAction(tr("Me&thods text for a paper..."), this, &MainWindow::showMethods);
    m_methods->setToolTip(tr("How the test was analyzed, in sentences to paste"));
    m_exportChart = file->addAction(icon("pqCaptureScreenshot"), tr("Export &chart..."), this,
                                    &MainWindow::exportChart);
    m_exportChart->setToolTip(tr("Write the chart as SVG, PDF or PNG"));
    m_exportVtp = file->addAction(tr("Export curve as &VTK (.vtp)..."), this, &MainWindow::exportVtp);
    m_exportCurveCsv = file->addAction(tr("Export c&urve as CSV..."), this, &MainWindow::exportCurveCsv);
    m_exportPmd = file->addAction(tr("Export for Platform &MaterialDigital (JSON-LD)..."), this,
                                  &MainWindow::exportPmd);
    file->addSeparator();
    m_addReference = file->addAction(icon("pqPlus"), tr("Add reference curve (PlotTracer)..."), this,
                                     &MainWindow::addReference);
    m_addReference->setToolTip(tr("Draw a curve digitized with PlotTracer beside this one"));
    m_clearReferences = file->addAction(tr("Remove reference curves"), this, [this] {
        m_session.references.clear();
        refresh();
    });
    file->addSeparator();
    QAction *options = file->addAction(icon("pqSettings"), tr("&Options..."), this,
                                       &MainWindow::showOptions);
    options->setMenuRole(QAction::PreferencesRole);
    file->addSeparator();
    file->addAction(tr("&Quit"), QKeySequence::Quit, qApp, &QApplication::quit);

    QMenu *cardMenu = menuBar()->addMenu(tr("&Card"));
    QAction *showCardAct = cardMenu->addAction(icon("msCard"), tr("&Show the material card"), this,
                                               &MainWindow::showCard);
    showCardAct->setIconText(tr("Material card"));
    showCardAct->setToolTip(tr("The material card: type what you know, or take it from a test"));
    cardMenu->addAction(tr("&New material card"), this, &MainWindow::newCard);
    cardMenu->addAction(tr("&Open material card..."), this, &MainWindow::openCard);
    m_takeFromTest = cardMenu->addAction(tr("&Take from this test..."), this, &MainWindow::takeFromTest);
    cardMenu->addAction(tr("&Density by weighing..."), this, &MainWindow::weighDensity);
    cardMenu->addSeparator();
    m_saveCard = cardMenu->addAction(tr("Sa&ve material card..."), this, &MainWindow::saveCard);
    m_saveCard->setToolTip(tr("Write the card for FreeCAD, GridForge and CalculiX"));

    QMenu *view = menuBar()->addMenu(tr("&View"));
    m_wholeCurve = view->addAction(icon("pqResetCamera"), tr("Show the &whole curve"), this,
                                   &MainWindow::showWholeCurve);
    m_wholeCurve->setToolTip(tr("Show the whole curve again, after zooming with the wheel or dragging"));
    m_zoomToWindow = view->addAction(icon("pqZoomToData"), tr("&Zoom to the modulus window"), this,
                                     &MainWindow::zoomToWindow);
    m_zoomToWindow->setToolTip(tr("Show the start of the curve, where the modulus is fitted"));
    view->addSeparator();
    for (const char *name : {"testDock", "propertiesDock", "resultsDock", "notesDock", "messagesDock"})
        view->addAction(findChild<QDockWidget *>(QLatin1String(name))->toggleViewAction());

    QMenu *help = menuBar()->addMenu(tr("&Help"));
    help->addAction(icon("pqHelp"), tr("&About MatterSense"), this, [this] {
        QMessageBox::about(
            this, tr("About MatterSense"),
            QStringLiteral("<h3>%1 %2</h3><p>%3</p><p>Build %4</p>"
                           "<p>Licensed under the GNU LGPL, version 2.1 or later.</p>")
                .arg(ms::core::applicationName(), ms::core::applicationVersion(),
                     ms::core::applicationSubtitle(), ms::core::applicationBuild()));
    });

    const std::pair<const char *, std::vector<QAction *>> bars[] = {
        {"Test", {openDataAct, openDmtaAct, openRecordAct, m_saveRecord}},
        {"Export", {m_exportReport, m_exportChart}},
        {"Card", {showCardAct}},
        {"Chart", {m_wholeCurve, m_zoomToWindow, m_addReference}}};
    for (const auto &[title, actions] : bars) {
        QToolBar *bar = addToolBar(tr(title));
        bar->setObjectName(QString::fromLatin1(title).toLower() + "Toolbar");
        bar->setIconSize({24, 24});
        for (QAction *a : actions)
            bar->addAction(a);
    }
}

MainWindow::~MainWindow()
{
    // While the window is taken apart its parts still speak: a dock says it
    // is hidden, the field being typed in reports its value. None of it
    // reaches a window half gone.
    for (QObject *part : findChildren<QObject *>())
        part->disconnect(this);
}

// --- Properties: one page for each row of the tree -------------------------------

// Procedure comes first: its mode (tension, compression, bending) decides
// which fields the other pages have.
QWidget *MainWindow::procedurePage()
{
    auto *page = new QWidget;
    auto *pf = new QFormLayout(page);
    m_profile = new QComboBox;
    m_profile->setObjectName(QStringLiteral("profile"));
    pf->addRow(tr("Procedure"), m_profile);
    m_procedureSays = wrapped({}, "procedureSays");
    m_procedureSays->setStyleSheet(QStringLiteral("color: palette(placeholder-text);"));
    m_procedureSays->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    pf->addRow(m_procedureSays);
    return page;
}

QWidget *MainWindow::dataPage()
{
    auto *data = new QWidget;
    auto *df = new QFormLayout(data);
    m_dataForm = df;
    auto *openBtn = new QPushButton(tr("Open data..."));
    openBtn->setObjectName(QStringLiteral("openData"));
    connect(openBtn, &QPushButton::clicked, this, &MainWindow::openData);
    m_file = wrapped(tr("No file open."), "fileName");
    df->addRow(openBtn);
    // Machine software writes long file names without spaces, which a
    // label cannot wrap; they must not widen the panel (seen on a testXpert
    // export: the panel was cut off). Shown elided, in full as a tooltip.
    m_file->setWordWrap(false);
    m_file->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    df->addRow(m_file);
    m_fileSpecimen = new QComboBox;
    m_fileSpecimen->setObjectName(QStringLiteral("fileSpecimen"));
    df->addRow(tr("Specimen in the file"), m_fileSpecimen);
    df->setRowVisible(m_fileSpecimen, false);
    m_forceColumn = new QComboBox;
    m_forceUnit = new QComboBox;
    m_extColumn = new QComboBox;
    m_extUnit = new QComboBox;
    m_forceColumn->setObjectName(QStringLiteral("forceColumn"));
    m_forceUnit->setObjectName(QStringLiteral("forceUnit"));
    m_extColumn->setObjectName(QStringLiteral("extensionColumn"));
    m_extUnit->setObjectName(QStringLiteral("extensionUnit"));
    df->addRow(tr("Force column"), m_forceColumn);
    df->addRow(tr("Force unit"), m_forceUnit);
    df->addRow(tr("Extension column"), m_extColumn);
    df->addRow(tr("Extension unit"), m_extUnit);
    // The machine's own time, kept in the record for joining camera frames
    // to the force by time. Optional, so "None" is a real choice; its unit
    // is shown only once a column is chosen.
    m_timeColumn = new QComboBox;
    m_timeUnit = new QComboBox;
    m_timeColumn->setObjectName(QStringLiteral("timeColumn"));
    m_timeUnit->setObjectName(QStringLiteral("timeUnit"));
    df->addRow(tr("Time column"), m_timeColumn);
    df->addRow(tr("Time unit"), m_timeUnit);
    m_readNotes = wrapped({}, "readNotes");
    m_readNotes->setStyleSheet(QStringLiteral("color: palette(placeholder-text);"));
    m_readNotes->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    df->addRow(m_readNotes);
    m_forceUnit->addItem(tr("Choose..."), QString());
    for (const QString &u : ms::core::knownUnits("force"))
        m_forceUnit->addItem(u, u);
    m_extUnit->addItem(tr("Choose..."), QString());
    for (const QString &u : ms::core::knownUnits("length") + ms::core::knownUnits("strain"))
        m_extUnit->addItem(u, u);
    m_timeUnit->addItem(tr("Choose..."), QString());
    for (const QString &u : ms::core::knownUnits("time"))
        m_timeUnit->addItem(u, u);
    // Optional: the machine's own compliance, taken out of the displacement.
    m_complianceButton = new QPushButton(tr("Machine compliance..."));
    m_complianceButton->setObjectName(QStringLiteral("complianceButton"));
    m_complianceButton->setToolTip(tr("Optional. A file of force against the machine's own "
                                      "displacement, measured without a specimen."));
    connect(m_complianceButton, &QPushButton::clicked, this, &MainWindow::chooseCompliance);
    m_clearCompliance = new QPushButton(tr("None"));
    m_clearCompliance->setObjectName(QStringLiteral("clearCompliance"));
    connect(m_clearCompliance, &QPushButton::clicked, this, [this] {
        m_session.setCompliance({});
        showSession();
        refresh();
    });
    m_complianceFile = wrapped(tr("Machine compliance: none"), "complianceFile");
    m_complianceFile->setWordWrap(false);
    m_complianceFile->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto *complianceRow = new QWidget;
    auto *crow = new QHBoxLayout(complianceRow);
    crow->setContentsMargins(0, 0, 0, 0);
    crow->addWidget(m_complianceButton);
    crow->addWidget(m_clearCompliance);
    df->addRow(complianceRow);
    df->addRow(m_complianceFile);
    return data;
}

// The specimen, and the fixture where the mode needs one.
QWidget *MainWindow::specimenPage()
{
    auto *spec = new QWidget;
    auto *sf = new QFormLayout(spec);
    m_id = new QLineEdit;
    m_id->setObjectName(QStringLiteral("specimenId"));
    m_material = new QLineEdit;
    m_material->setObjectName(QStringLiteral("material"));
    sf->addRow(tr("Specimen id"), m_id);
    sf->addRow(tr("Material"), m_material);
    m_shape = new QComboBox;
    m_shape->setObjectName(QStringLiteral("shape"));
    m_shape->addItem(tr("Rectangular"));
    m_shape->addItem(tr("Round"));
    m_shape->addItem(tr("Tube"));
    m_shape->addItem(tr("Cross-section area given"));
    sf->addRow(tr("Shape"), m_shape);

    // One form, so every field lines up; the shape and mode decide which
    // rows show.
    for (auto [label, edit, name] :
         {std::tuple{tr("Width (mm)"), &m_width, "width"},
          std::tuple{tr("Thickness (mm)"), &m_thickness, "thickness"},
          std::tuple{tr("Diameter (mm)"), &m_diameter, "diameter"},
          std::tuple{tr("Outer diameter (mm)"), &m_outer, "outerDiameter"},
          std::tuple{tr("Inner diameter (mm)"), &m_inner, "innerDiameter"},
          std::tuple{tr("Cross-section S0 (mm2)"), &m_area, "area"}}) {
        *edit = new QLineEdit;
        (*edit)->setObjectName(QLatin1String(name));
        sf->addRow(label, *edit);
    }
    m_specForm = sf;
    m_s0 = wrapped({}, "s0");
    sf->addRow(tr("S0"), m_s0);
    m_gauge = new QLineEdit;
    m_gauge->setObjectName(QStringLiteral("gaugeLength"));
    sf->addRow(tr("Gauge length Le (mm)"), m_gauge);
    m_span = new QLineEdit;
    m_span->setObjectName(QStringLiteral("span"));
    sf->addRow(tr("Support span L (mm)"), m_span);
    m_loadingSpan = new QLineEdit;
    m_loadingSpan->setObjectName(QStringLiteral("loadingSpan"));
    sf->addRow(tr("Loading span (mm)"), m_loadingSpan);
    m_deflectionAt = new QComboBox;
    m_deflectionAt->setObjectName(QStringLiteral("deflectionAt"));
    m_deflectionAt->addItem(tr("Choose..."), QString());
    m_deflectionAt->addItem(tr("Loading points (crosshead)"), QStringLiteral("loading-points"));
    m_deflectionAt->addItem(tr("Mid-span (deflectometer)"), QStringLiteral("mid-span"));
    sf->addRow(tr("Deflection measured at"), m_deflectionAt);
    return spec;
}

QWidget *MainWindow::resultPage()
{
    m_resultSays = wrapped({}, "resultSays");
    m_resultSays->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_resultSays->setMargin(9);
    m_resultSays->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    return m_resultSays;
}

void MainWindow::connectInputs()
{
    showShapeRows();

    // Long column names and procedure titles must not widen the panel.
    // Nothing in it may make the panel wider than it shows (the walkthrough
    // checks): every list and label sizes down.
    for (QComboBox *c : {m_fileSpecimen, m_forceColumn, m_extColumn, m_profile, m_forceUnit,
                         m_extUnit, m_timeColumn, m_timeUnit, m_shape, m_deflectionAt}) {
        c->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        c->setMinimumContentsLength(8);
    }

    // Every edit goes to the session and the outcome is redrawn.
    for (QComboBox *c : {m_forceColumn, m_forceUnit, m_extColumn, m_extUnit, m_timeUnit,
                         m_deflectionAt})
        connect(c, &QComboBox::currentIndexChanged, this, [this] { readInputs(); });
    // Another time column: its unit as the file states it, when MatterSense
    // reads that unit; otherwise left to choose.
    connect(m_timeColumn, &QComboBox::currentIndexChanged, this, [this] {
        if (m_updating)
            return;
        const auto *t = m_session.table();
        const QString column = m_timeColumn->currentData().toString();
        const QString unit = t && !column.isEmpty() ? ms::core::columnUnit(*t, column) : QString();
        m_updating = true;
        selectUnit(m_timeUnit, ms::core::siFactor(unit, "time") ? unit : QString(), {"time"});
        m_updating = false;
        readInputs();
    });
    // Another specimen of the file: read it afresh, as a new file.
    connect(m_fileSpecimen, &QComboBox::currentIndexChanged, this, [this] {
        const QString title = m_fileSpecimen->currentData().toString();
        const auto *t = m_session.table();
        if (m_updating || title.isEmpty() || !t)
            return;
        const bool asked = m_session.next().field == "fileSpecimen";
        if (title == t->fileSpecimen && !asked)
            return;
        const QString err = m_session.openData(t->path, title);
        if (!err.isEmpty()) {
            say(tr("The specimen could not be read: %1").arg(err), Tone::Problem);
        }
        showSession();
        refresh();
    });
    connect(m_shape, &QComboBox::currentIndexChanged, this, [this] {
        showShapeRows();
        readInputs();
    });
    for (QLineEdit *e : {m_id, m_material, m_width, m_thickness, m_diameter, m_outer, m_inner,
                         m_area, m_gauge, m_span, m_loadingSpan})
        connect(e, &QLineEdit::textChanged, this, [this] { readInputs(); });
    connect(m_profile, &QComboBox::currentIndexChanged, this, [this](int i) {
        if (m_profile->itemData(i).toString() == QLatin1String(kProfileFile) || m_updating)
            return;
        m_session.profile = m_profile->itemData(i).toString();
        showShapeRows();
        readInputs();
    });
    connect(m_profile, &QComboBox::activated, this, [this](int i) {
        if (m_profile->itemData(i).toString() != QLatin1String(kProfileFile))
            return;
        const QString path = chooseFile(false, tr("Choose a profile file"),
                                        tr("MatterSense profiles (*.json)"), {});
        const auto p = path.isEmpty() ? ms::core::ProfileOrError{} : ms::core::loadProfile(path);
        if (p.profile) {
            m_profileFile = path;
            m_session.profile = path;
        } else if (!path.isEmpty()) {
            say(tr("That profile cannot be used: %1").arg(p.error), Tone::Problem);
        }
        showSession();
        refresh();
    });
}

// --- The docks ------------------------------------------------------------------

void MainWindow::buildDocks()
{
    auto dock = [this](const QString &title, const char *name, QWidget *content) {
        auto *d = new QDockWidget(title, this);
        d->setObjectName(QLatin1String(name));
        d->setWidget(content);
        return d;
    };

    m_tree = new QTreeWidget;
    m_tree->setObjectName(QStringLiteral("testTree"));
    m_tree->setColumnCount(2);
    m_tree->setHeaderHidden(true);
    m_tree->setIconSize({20, 20});
    m_tree->setTextElideMode(Qt::ElideMiddle);
    m_tree->header()->setStretchLastSection(true);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    auto row = [this](const QString &name) {
        auto *i = new QTreeWidgetItem(m_tree, {name});
        i->setExpanded(true);
        return i;
    };
    m_procedureRow = row(tr("Procedure"));
    m_dataRow = row(tr("Data"));
    m_specimenRow = row(tr("Specimen"));
    m_referencesRow = row(tr("Reference curves"));
    m_notesRow = row(tr("Notes on the curve"));
    m_resultsRow = row(tr("Results"));
    m_dmtaRow = row(tr("DMTA"));
    m_cardRow = row(tr("Material card"));
    m_cardRow->setExpanded(false);
    // A click opens the row's properties even when it is the current row
    // already (its panel may have been covered since).
    connect(m_tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *i) { openRow(i); });
    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *i) {
        if (i && m_tree->hasFocus())
            openRow(i);  // the arrow keys
    });

    m_pages = new PageStack;
    for (QWidget *page : {procedurePage(), dataPage(), specimenPage(), resultPage(), m_dmta->inputs()})
        m_pages->addWidget(page);
    auto *panel = new PanelScroll;
    m_properties = panel;
    m_properties->setObjectName(QStringLiteral("properties"));
    m_properties->setWidget(m_pages);
    m_properties->setWidgetResizable(true);
    m_properties->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_properties->setFrameShape(QFrame::NoFrame);
    panel->measure(m_pages);

    QDockWidget *test = dock(tr("Test"), "testDock", m_tree);
    QDockWidget *properties = dock(tr("Properties"), "propertiesDock", m_properties);
    addDockWidget(Qt::LeftDockWidgetArea, test);
    splitDockWidget(test, properties, Qt::Vertical);

    m_messages = new QPlainTextEdit;
    m_messages->setObjectName(QStringLiteral("messages"));
    m_messages->setReadOnly(true);
    m_messagesDock = dock(tr("Messages"), "messagesDock", m_messages);
    m_resultsDock = dock(tr("Results"), "resultsDock", buildResults());
    m_notesDock = dock(tr("Notes on the curve"), "notesDock", buildNotes());
    addDockWidget(Qt::BottomDockWidgetArea, m_resultsDock);
    tabifyDockWidget(m_resultsDock, m_notesDock);
    tabifyDockWidget(m_notesDock, m_messagesDock);
    m_messagesDock->raise();
    // The left docks have the window's full height; what is below the chart
    // is as wide as the chart.
    setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
    for (QDockWidget *d : {m_resultsDock, m_notesDock, m_messagesDock, test, properties}) {
        connect(d, &QDockWidget::topLevelChanged, this, &MainWindow::nameDocksOnce);
        connect(d, &QDockWidget::dockLocationChanged, this, &MainWindow::nameDocksOnce);
        connect(d, &QDockWidget::visibilityChanged, this, &MainWindow::nameDocksOnce);
    }
}

// A panel in a group is named by its tab, one on its own by its title bar.
void MainWindow::nameDocksOnce()
{
    if (m_naming)
        return;
    m_naming = true;
    // Once the move is over, when the groups are what they will be.
    QTimer::singleShot(0, this, [this] {
        m_naming = false;
        for (QDockWidget *d : findChildren<QDockWidget *>()) {
            const bool tabbed = !d->isFloating() && !tabifiedDockWidgets(d).isEmpty();
            QWidget *bar = d->titleBarWidget();
            if (tabbed && !bar) {
                auto *none = new QWidget(d);
                none->setFixedHeight(0);
                d->setTitleBarWidget(none);
            } else if (!tabbed && bar) {
                d->setTitleBarWidget(nullptr);
                bar->deleteLater();
            }
        }
    });
}

QWidget *MainWindow::buildCenter()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(4);

    // What must not be missed stands over the chart as well as in Messages.
    auto *notice = new QWidget;
    auto *noticeRow = new QHBoxLayout(notice);
    noticeRow->setContentsMargins(6, 4, 6, 0);
    m_notices = wrapped({}, "notices");
    m_addUnlisted = new QPushButton(tr("Add them to the record's manifest"));
    m_addUnlisted->setObjectName(QStringLiteral("addUnlisted"));
    connect(m_addUnlisted, &QPushButton::clicked, this, &MainWindow::addUnlisted);
    noticeRow->addWidget(m_notices, 1);
    noticeRow->addWidget(m_addUnlisted, 0, Qt::AlignTop);
    v->addWidget(notice);

    m_emptyState = wrapped(tr("No analysis yet. The stress-strain curve and the results "
                              "appear here once the steps on the left are done.\n\n"
                              "No test? Choose Material card on the left and type what you know."),
                           "emptyState");
    m_emptyState->setAlignment(Qt::AlignCenter);
    QFont big = m_emptyState->font();
    big.setPointSizeF(big.pointSizeF() * 1.25);
    m_emptyState->setFont(big);
    m_emptyState->setFixedWidth(460);

    // The chart area: VTK's own charting inside Qt (never Qt Charts, which is
    // GPL-3.0-only and would force MatterSense's licence to GPL).
    m_chart = new QVTKOpenGLNativeWidget;
    m_chart->setObjectName(QStringLiteral("chart"));
    m_chart->setMinimumHeight(200);
    vtkNew<vtkGenericOpenGLRenderWindow> renderWindow;
    m_chart->setRenderWindow(renderWindow);
    m_view = vtkSmartPointer<vtkContextView>::New();
    m_view->SetRenderWindow(renderWindow);
    m_chartXY = vtkSmartPointer<AnnotatedChart>::New();
    // Dragging an edge of the modulus window moves it: the session refits.
    m_chartXY->onWindowMoved = [this](double from, double to) {
        m_session.modulusWindow = std::make_pair(from / 100.0, to / 100.0);
        showWindowFields();
        refresh();
    };
    m_chartXY->GetAxis(vtkAxis::BOTTOM)->SetTitle("Strain (%)");
    m_chartXY->GetAxis(vtkAxis::LEFT)->SetTitle("Stress (MPa)");
    m_chartXY->SetShowLegend(true);
    // Bottom right: a tensile curve rises to the top left and top right,
    // the bottom right stays clear until fracture.
    m_chartXY->GetLegend()->SetHorizontalAlignment(vtkChartLegend::RIGHT);
    m_chartXY->GetLegend()->SetVerticalAlignment(vtkChartLegend::BOTTOM);
    m_view->GetScene()->AddItem(m_chartXY);

    // The modulus window: drag its dashed edges on the chart, or type it.
    m_windowRow = new QWidget;
    auto *wr = new QHBoxLayout(m_windowRow);
    wr->setContentsMargins(6, 4, 6, 0);
    auto *hint = new QLabel(tr("Modulus window: drag its dashed edges on the chart (the wheel zooms), "
                            "or type it."));
    hint->setObjectName(QStringLiteral("windowHint"));
    wr->addWidget(hint, 1);
    m_windowFrom = new QLineEdit;
    m_windowFrom->setObjectName(QStringLiteral("windowFrom"));
    m_windowTo = new QLineEdit;
    m_windowTo->setObjectName(QStringLiteral("windowTo"));
    for (auto [text, edit] : {std::pair{tr("From (%)"), m_windowFrom},
                              std::pair{tr("To (%)"), m_windowTo}}) {
        auto *l = new QLabel(text);
        l->setBuddy(edit);
        edit->setMaximumWidth(80);
        wr->addWidget(l);
        wr->addWidget(edit);
        connect(edit, &QLineEdit::editingFinished, this, [this] { readWindowFields(); });
    }
    m_windowReset = new QPushButton(tr("Use the procedure's window"));
    m_windowReset->setObjectName(QStringLiteral("windowReset"));
    connect(m_windowReset, &QPushButton::clicked, this, [this] {
        m_session.modulusWindow.reset();
        showWindowFields();
        refresh();
    });
    wr->addWidget(m_windowReset);
    auto *chart = new QWidget;
    auto *cv = new QVBoxLayout(chart);
    cv->setContentsMargins(0, 0, 0, 0);
    cv->setSpacing(4);
    cv->addWidget(m_windowRow);
    cv->addWidget(m_chart, 1);
    m_center = new QStackedWidget;
    m_center->setObjectName(QStringLiteral("center"));
    m_center->addWidget(chart);
    v->addWidget(m_center, 1);
    // In the middle of the chart's own place, until there is a curve there.
    auto *over = new QHBoxLayout(m_chart);
    over->addWidget(m_emptyState, 0, Qt::AlignCenter);

    m_cardView = new CardView;
    m_center->addWidget(m_cardView);
    m_dmta = new DmtaView;
    m_center->addWidget(m_dmta);
    connect(m_dmta, &DmtaView::openWanted, this, &MainWindow::openDmta);
    connect(m_dmta, &DmtaView::changed, this, [this] {
        showDmtaRow();
        showCardRow();
        enableExports();
        showNext();
    });
    connect(m_cardView, &CardView::edited, this, &MainWindow::cardEdited);
    connect(m_cardView, &CardView::newWanted, this, &MainWindow::newCard);
    connect(m_cardView, &CardView::openWanted, this, &MainWindow::openCard);
    connect(m_cardView, &CardView::saveWanted, this, &MainWindow::saveCard);
    connect(m_cardView, &CardView::takeWanted, this, &MainWindow::takeFromTest);
    connect(m_cardView, &CardView::weighWanted, this, &MainWindow::weighDensity);
    connect(m_cardView, &CardView::curveFileWanted, this, &MainWindow::readCurveFile);
    return w;
}

// The results, and beside them how far they can be trusted.
QWidget *MainWindow::buildResults()
{
    m_conformity = wrapped({}, "conformity");
    m_flags = wrapped({}, "flags");

    m_results = new QTableWidget(0, 6);
    m_results->setObjectName(QStringLiteral("results"));
    m_results->setHorizontalHeaderLabels({tr("Result"), tr("Value"), tr("Unit"), tr("Reported"),
                                          tr("Reported is"), tr("How, or why not")});
    m_results->horizontalHeaderItem(ReportedColumn)->setToolTip(
        tr("Type the value a paper or the machine's software gave, such as 205 or 205 GPa, to compare it"));
    // How or why not takes the width there is and wraps, so a reason is
    // never cut off.
    m_results->horizontalHeader()->setSectionResizeMode(HowColumn, QHeaderView::Stretch);
    connect(m_results->horizontalHeader(), &QHeaderView::sectionResized, m_results,
            &QTableWidget::resizeRowsToContents);
    m_results->verticalHeader()->setVisible(false);
    // Only the Reported cells take typing (showResults).
    m_results->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::SelectedClicked
                               | QAbstractItemView::EditKeyPressed | QAbstractItemView::AnyKeyPressed);
    m_results->setWordWrap(true);
    connect(m_results, &QTableWidget::cellChanged, this, [this](int row, int column) {
        if (!m_updating && column == ReportedColumn)
            readReported(row);
    });
    m_results->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_results->setFrameShape(QFrame::NoFrame);

    // Whose the reported values are, and the file's own at a click.
    m_reportedRow = new QWidget;
    auto *rh = new QHBoxLayout(m_reportedRow);
    rh->setContentsMargins(6, 2, 6, 4);
    rh->addWidget(new QLabel(tr("Reported by")));
    m_reportedFrom = new QLineEdit;
    m_reportedFrom->setObjectName(QStringLiteral("reportedFrom"));
    m_reportedFrom->setPlaceholderText(tr("a paper's DOI, a laboratory, the machine"));
    connect(m_reportedFrom, &QLineEdit::editingFinished, this, [this] {
        if (m_updating || m_session.reported.from == m_reportedFrom->text().trimmed())
            return;
        m_session.reported.from = m_reportedFrom->text().trimmed();
        m_session.analyse();
    });
    rh->addWidget(m_reportedFrom, 1);
    m_reportedInFile = new QPushButton(tr("Compare with the file's own"));
    m_reportedInFile->setToolTip(tr("Put the results the machine's software wrote in the file in the Reported column"));
    connect(m_reportedInFile, &QPushButton::clicked, this, [this] {
        m_session.reported = ms::core::reportedInFile(*m_session.table(), m_session.profile);
        refresh();
    });
    rh->addWidget(m_reportedInFile);
    auto *table = new QWidget;
    auto *tl = new QVBoxLayout(table);
    tl->setContentsMargins(0, 0, 0, 0);
    tl->setSpacing(0);
    tl->addWidget(m_results, 1);
    tl->addWidget(m_reportedRow);

    auto *trust = new QWidget;
    auto *tv = new QVBoxLayout(trust);
    tv->addWidget(m_conformity);
    tv->addWidget(m_flags);
    tv->addStretch(1);
    auto *scroll = new QScrollArea;
    scroll->setWidget(trust);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *split = new QSplitter(Qt::Horizontal);
    split->addWidget(table);
    split->addWidget(scroll);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);
    split->setSizes({620, 420});
    m_resultPages = new QStackedWidget;
    m_resultPages->addWidget(split);
    m_resultPages->addWidget(m_dmta->results());
    return m_resultPages;
}

QWidget *MainWindow::buildNotes()
{
    // Notes on the curve: the user's own, drawn on the chart and kept in
    // the record. A note at one strain, or over a span of strain.
    auto *notes = new QWidget;
    auto *nv = new QVBoxLayout(notes);
    m_notesTable = new QTableWidget(0, 3);
    m_notesTable->setObjectName(QStringLiteral("notes"));
    m_notesTable->setHorizontalHeaderLabels({tr("At strain (%)"), tr("To strain (%)"), tr("Note")});
    m_notesTable->horizontalHeader()->setStretchLastSection(true);
    m_notesTable->verticalHeader()->setVisible(false);
    connect(m_notesTable, &QTableWidget::cellChanged, this, [this] { readNotes(); });
    nv->addWidget(m_notesTable, 1);
    m_noteButtons = new QWidget;
    auto *nb = new QHBoxLayout(m_noteButtons);
    nb->setContentsMargins(0, 0, 0, 0);
    for (auto [text, fn] : {std::pair{tr("Add note"), 0}, std::pair{tr("Add span"), 1},
                            std::pair{tr("Remove note"), 2}}) {
        auto *b = new QPushButton(text);
        nb->addWidget(b);
        connect(b, &QPushButton::clicked, this, [this, fn = fn] {
            if (fn == 2) {
                const int row = m_notesTable->currentRow();
                if (row >= 0 && row < int(m_session.curveNotes.size()))
                    m_session.curveNotes.erase(m_session.curveNotes.begin() + row);
                showNotes();
                showChart();
                showTree();
            } else {
                addNote(fn == 1);
            }
        });
    }
    nb->addStretch(1);
    nv->addWidget(m_noteButtons);
    return notes;
}

// --- The tree -------------------------------------------------------------------

namespace {

enum Page { ProcedurePage, DataPage, SpecimenPage, ResultPage, DmtaPage };

// The rows under `parent`, made to be these and no others. Rows are kept
// where they can be, so the chosen one stays chosen.
struct Row {
    QString name, value, tip;
    QIcon icon;
    int result = -1;  // which of the document's results
};

void setRows(QTreeWidgetItem *parent, const std::vector<Row> &rows)
{
    while (parent->childCount() > int(rows.size()))
        delete parent->takeChild(parent->childCount() - 1);
    for (int i = 0; i < int(rows.size()); ++i) {
        QTreeWidgetItem *r = i < parent->childCount() ? parent->child(i) : new QTreeWidgetItem(parent);
        r->setText(0, rows[i].name);
        r->setText(1, rows[i].value);
        r->setIcon(0, rows[i].icon);
        r->setToolTip(0, rows[i].tip);
        r->setToolTip(1, rows[i].value);
        r->setData(0, Qt::UserRole, rows[i].result);
    }
}

} // namespace

void MainWindow::showTree()
{
    static const QIcon procedure = icon("pqAdvanced"), data = icon("pqNodeSetData"),
                       column = icon("pqPointData"), specimen = icon("msSpecimen"),
                       size = icon("pqRuler"), curve = icon("msCurve"), note = icon("msNote"),
                       results = icon("FEM_PostPipelineFromResult");
    static const QIcon none(column.pixmap(QSize(20, 20), 1.0, QIcon::Disabled));
    const ms::core::Step step = m_session.next();
    const auto &a = m_session.analysis();
    const auto *t = m_session.table();

    // Which row the next step is about. The modulus window is on the chart
    // and has no row.
    static const QStringList dataFields{"data", "fileSpecimen", "forceColumn", "forceUnit",
                                        "extensionColumn", "extensionUnit", "timeColumn",
                                        "timeUnit", "compliance"};
    QTreeWidgetItem *next = step.ready || step.field == "modulusWindow" ? nullptr
                            : step.field == "profile"                   ? m_procedureRow
                            : dataFields.contains(step.field)           ? m_dataRow
                                                                        : m_specimenRow;
    // A compliance table is read last, with the specimen already in.
    const bool specimenDone = !next || step.field == "compliance";

    auto show = [&](QTreeWidgetItem *row, const QIcon &base, bool done, const QString &value) {
        row->setText(1, value);
        row->setToolTip(1, value);
        if (row == next) {
            row->setIcon(0, marked(base, toneColor(Tone::Warning)));
            row->setToolTip(0, tr("Missing: %1").arg(step.text));
        } else if (done) {
            row->setIcon(0, marked(base, toneColor(Tone::Done)));
            row->setToolTip(0, value.isEmpty() ? tr("Done") : tr("Done: %1").arg(value));
        } else {
            row->setIcon(0, base);
            row->setToolTip(0, tr("Comes after the steps above it"));
        }
    };

    const auto p = m_session.profile.isEmpty() ? ms::core::ProfileOrError{}
                                               : ms::core::loadProfile(m_session.profile);
    show(m_procedureRow, procedure, bool(p.profile),
         !p.profile ? QString()
         : p.profile->designation.isEmpty() ? p.profile->title : p.profile->designation);
    if (p.profile) {
        int unconfirmed = 0;
        for (const auto &use : p.profile->parameters)
            unconfirmed += !use.confirmed;
        const QString mode = p.profile->mode == "flexure"       ? tr("Bending")
                             : p.profile->mode == "compression" ? tr("Compression")
                                                                : tr("Tension");
        const QString held = p.profile->fixture == "three-point"  ? tr(", three-point")
                             : p.profile->fixture == "four-point" ? tr(", four-point")
                                                                  : QString();
        m_procedureSays->setText(
            tr("%1\n%2%3.\n%4").arg(p.profile->displayName(), mode, held,
                unconfirmed == 0 ? tr("Every parameter is confirmed from the standard's text.")
                                 : tr("%1 of %2 parameters are not yet confirmed from the standard's text.")
                                       .arg(unconfirmed).arg(p.profile->parameters.size())));
    } else {
        m_procedureSays->setText(tr("The standard your test follows decides what else is asked for."));
    }

    const auto &m = m_session.mapping;
    show(m_dataRow, data, t && next != m_procedureRow, t ? QFileInfo(t->path).fileName() : QString());
    std::vector<Row> rows;
    if (t) {
        auto named = [&](const QString &name, const QString &col, const QString &unit) {
            rows.push_back({name, col.isEmpty() ? tr("not chosen") : unit.isEmpty() ? col : tr("%1, in %2").arg(col, unit),
                            tr("A column of the file"), column});
        };
        const QString word = m_session.displacementWord();
        named(tr("Force"), m.forceColumn, m.forceUnit);
        named(word.left(1).toUpper() + word.mid(1), m.extensionColumn, m.extensionUnit);
        if (!m.timeColumn.isEmpty())
            named(tr("Time"), m.timeColumn, m.timeUnit);
        if (!m_session.compliance().isEmpty())
            rows.push_back({tr("Machine compliance"), QFileInfo(m_session.compliance()).fileName(),
                            tr("Taken out of the displacement"), column});
    }
    setRows(m_dataRow, rows);

    const Specimen &s = m_session.specimen;
    QStringList who;
    for (const QString &x : {s.id, s.material})
        if (!x.isEmpty())
            who << x;
    show(m_specimenRow, specimen, specimenDone, who.join(", "));
    rows.clear();
    auto mm = [](double si) { return QString::number(si * 1e3, 'g', 8) + " mm"; };
    if (const auto area = ms::core::crossSection(s); area.area)
        rows.push_back({tr("Cross-section"), QString::number(*area.area * 1e6, 'g', 6) + " mm2", {}, size});
    if (m_session.mode() == "flexure") {
        if (m_session.fixture.span)
            rows.push_back({tr("Support span"), mm(*m_session.fixture.span), {}, size});
        if (m_session.fixtureKind() == "four-point" && m_session.fixture.loadingSpan)
            rows.push_back({tr("Loading span"), mm(*m_session.fixture.loadingSpan), {}, size});
    } else if (s.gaugeLength) {
        rows.push_back({m_session.mode() == "compression" ? tr("Length L0") : tr("Gauge length"),
                        mm(*s.gaugeLength), {}, size});
    }
    setRows(m_specimenRow, rows);

    rows.clear();
    for (const auto &r : m_session.references)
        rows.push_back({tr("Curve %1").arg(rows.size() + 1), r.shownName(), tr("Drawn beside the test's curve; never analysed"), curve});
    setRows(m_referencesRow, rows);
    m_referencesRow->setIcon(0, curve);
    m_referencesRow->setHidden(rows.empty());

    const auto notes = m_session.curveNotes.size();
    m_notesRow->setIcon(0, note);
    m_notesRow->setText(1, notes ? QString::number(notes) : QString());
    m_notesRow->setToolTip(0, a ? tr("Your own notes, drawn on the chart and kept in the record")
                                : tr("Notes can be added once the test is analysed"));

    rows.clear();
    if (a) {
        const QJsonArray found = a->doc.value("results").toArray();
        for (int i = 0; i < found.size(); ++i) {
            const QJsonObject r = found[i].toObject(), rep = r.value("reported").toObject();
            const bool det = r.value("status").toString() == "determined";
            rows.push_back({r.value("id").toString(),
                            det ? rep.value("value").toString() + " " + rep.value("unit").toString()
                                : tr("not determined"),
                            r.value("name").toString(), det ? column : none, i});
        }
    }
    show(m_resultsRow, results, bool(a), {});
    setRows(m_resultsRow, rows);

    // Properties go where the next step is, once it moves to another row.
    // While it stays, whatever page the user opened stays too; and when
    // nothing is missing any more, the page they are on is left alone.
    if (next && next != m_followed) {
        m_tree->setCurrentItem(next);
        openRow(next);
    }
    m_followed = next;
    showDmtaRow();
    showCardRow();
    showResult();
}

void MainWindow::openRow(QTreeWidgetItem *row)
{
    QTreeWidgetItem *top = row->parent() ? row->parent() : row;
    if (top == m_procedureRow)
        m_pages->setCurrentIndex(ProcedurePage);
    else if (top == m_dataRow)
        m_pages->setCurrentIndex(DataPage);
    else if (top == m_specimenRow)
        m_pages->setCurrentIndex(SpecimenPage);
    else if (top == m_dmtaRow)
        m_pages->setCurrentIndex(DmtaPage);
    else
        m_pages->setCurrentIndex(ResultPage);
    m_properties->verticalScrollBar()->setValue(0);
    if (top == m_cardRow) {
        m_center->setCurrentWidget(m_cardView);
        m_cardView->showGroup(row == top ? QString() : row->text(0));
    } else if (top == m_dmtaRow) {
        m_center->setCurrentWidget(m_dmta);
        m_resultPages->setCurrentIndex(1);
        m_dmtaLast = true;
        if (m_dmta->ready()) {
            m_resultsDock->show();
            m_resultsDock->raise();
            if (const int i = row->data(0, Qt::UserRole).toInt(); row != top && i >= 0)
                m_dmta->results()->selectRow(i);
        }
    } else {
        m_center->setCurrentIndex(0);
        m_resultPages->setCurrentIndex(0);
        m_dmtaLast = false;
    }
    m_units->setText(m_dmtaLast ? tr("temperature in °C, modulus in MPa") : tr("strain in %, stress in MPa"));
    enableExports();
    showCardRow();
    showNext();
    if (top == m_notesRow) {
        m_notesDock->show();
        m_notesDock->raise();
    } else if (top == m_resultsRow) {
        m_resultsDock->show();
        m_resultsDock->raise();
        // The table lists the results in the tree's order.
        if (const int i = row->data(0, Qt::UserRole).toInt(); row != top && i >= 0)
            m_results->selectRow(i);
    }
    showResult();
}

void MainWindow::showResult()
{
    if (m_pages->currentIndex() != ResultPage)
        return;
    const QTreeWidgetItem *row = m_tree->currentItem();
    const QTreeWidgetItem *top = row && row->parent() ? row->parent() : row;
    const auto &a = m_session.analysis();
    if (top == m_cardRow) {
        m_resultSays->setText(tr("Type any value in the unit you have it in. What is left empty is left out of the "
                                 "card.\n\nSaving writes <name>.FCMat for FreeCAD and GridForge. With stiffness and "
                                 "Poisson's ratio it also writes <name>-material.inp for CalculiX, PrePoMax and "
                                 "Abaqus, in mm, N and s; with a plastic curve, that curve for each of them."));
    } else if (top == m_notesRow) {
        m_resultSays->setText(a ? tr("Add notes in the panel under the chart: one at a strain, or over a "
                                     "span of strain.")
                                : tr("Notes can be added once the test is analysed."));
    } else if (top == m_referencesRow) {
        m_resultSays->setText(tr("Drawn beside the test's curve and kept in the record; never analysed. "
                                 "File > Remove reference curves takes them away."));
    } else if (!a) {
        m_resultSays->setText(tr("No results yet: %1").arg(m_session.next().text));
    } else if (!row || row == top) {
        m_resultSays->setText(tr("Choose a result to see what it is and how it was found."));
    } else {
        const QJsonObject r = a->doc.value("results").toArray().at(row->data(0, Qt::UserRole).toInt()).toObject();
        const QJsonObject rep = r.value("reported").toObject();
        m_resultSays->setText(
            r.value("status").toString() == "determined"
                ? tr("%1 = %2 %3\n\n%4").arg(r.value("id").toString(), rep.value("value").toString(),
                                             rep.value("unit").toString(), r.value("name").toString())
                : tr("%1, not determined\n\n%2\n\nWhy: %3").arg(r.value("id").toString(),
                      r.value("name").toString(), r.value("reason").toString()));
    }
}

// --- What is said ------------------------------------------------------------------

void MainWindow::say(const QString &text, Tone tone)
{
    appendLine(m_messages, text, tone);
    if (tone == Tone::Problem) {
        m_problem = text;
    } else if (tone == Tone::Done) {
        m_problem.clear();
        statusBar()->showMessage(text, 6000);
    }
    showNotices();
}

void MainWindow::showNotices()
{
    QStringList lines = m_session.notices();
    if (!m_prefsProblem.isEmpty())
        lines << m_prefsProblem;
    if (!m_problem.isEmpty())
        lines << m_problem;
    m_notices->setText(lines.join("\n"));
    const QColor c = toneColor(m_problem.isEmpty() ? Tone::Warning : Tone::Problem);
    m_notices->setStyleSheet(QStringLiteral("QLabel#notices { color: %1; font-weight: 600; }").arg(c.name()));
    m_notices->setVisible(!lines.isEmpty());
    m_addUnlisted->setVisible(!m_session.unlisted().isEmpty());
    m_notices->parentWidget()->setVisible(!lines.isEmpty() || !m_session.unlisted().isEmpty());
}

QString MainWindow::chooseFile(bool save, const QString &caption, const QString &filter,
                               const QString &suggested)
{
    static QString lastDir;
    QFileDialog dlg(this, caption, lastDir, filter);
    dlg.setAcceptMode(save ? QFileDialog::AcceptSave : QFileDialog::AcceptOpen);
    dlg.setFileMode(save ? QFileDialog::AnyFile : QFileDialog::ExistingFile);
    if (!s_nativeDialogs)
        dlg.setOption(QFileDialog::DontUseNativeDialog);
    if (!suggested.isEmpty())
        dlg.selectFile(suggested);
    if (dlg.exec() != QDialog::Accepted || dlg.selectedFiles().isEmpty())
        return {};
    const QString path = dlg.selectedFiles().front();
    lastDir = QFileInfo(path).absolutePath();
    return path;
}

QStringList MainWindow::chooseFiles(const QString &caption, const QString &filter)
{
    static QString lastDir;
    QFileDialog dlg(this, caption, lastDir, filter);
    dlg.setFileMode(QFileDialog::ExistingFiles);
    if (!s_nativeDialogs)
        dlg.setOption(QFileDialog::DontUseNativeDialog);
    if (dlg.exec() != QDialog::Accepted || dlg.selectedFiles().isEmpty())
        return {};
    lastDir = QFileInfo(dlg.selectedFiles().front()).absolutePath();
    return dlg.selectedFiles();
}

// --- Session to widgets and back ------------------------------------------------

void MainWindow::showSession()
{
    m_updating = true;
    const auto *t = m_session.table();
    const QString fileText = t ? QFileInfo(t->path).fileName()
                                     + (m_session.recordDir().isEmpty()
                                            ? QString()
                                            : tr(" (in the record %1)").arg(m_session.recordDir()))
                               : tr("No file open.");
    m_file->setToolTip(t ? t->path : QString());
    m_file->setText(m_file->fontMetrics().elidedText(fileText, Qt::ElideMiddle, 320));
    // A file of several specimens side by side: which one, chosen here.
    m_fileSpecimen->clear();
    const bool several = t && t->fileSpecimens.size() > 1;
    if (several) {
        m_fileSpecimen->addItem(tr("Choose..."), QString());
        for (const QString &title : t->fileSpecimens)
            m_fileSpecimen->addItem(title, title);
        if (m_session.next().field != "fileSpecimen")
            select(m_fileSpecimen, t->fileSpecimen);
    }
    m_dataForm->setRowVisible(m_fileSpecimen, several);
    for (QComboBox *c : {m_forceColumn, m_extColumn, m_timeColumn}) {
        c->clear();
        c->addItem(c == m_timeColumn ? tr("None") : tr("Choose..."), QString());
        if (t)
            for (int i = 0; i < t->names.size(); ++i)
                // A name the file repeats is one choice: the name means the
                // first such column (the read notes say so).
                if (t->names.indexOf(t->names[i]) == i)
                    c->addItem(t->names[i] + (t->units.value(i).isEmpty() ? QString()
                                                                          : " (" + t->units[i] + ")"),
                               t->names[i]);
    }
    select(m_forceColumn, m_session.mapping.forceColumn);
    select(m_extColumn, m_session.mapping.extensionColumn);
    selectUnit(m_forceUnit, m_session.mapping.forceUnit, {"force"});
    selectUnit(m_extUnit, m_session.mapping.extensionUnit, {"length", "strain"});
    select(m_timeColumn, m_session.mapping.timeColumn);
    selectUnit(m_timeUnit, m_session.mapping.timeUnit, {"time"});
    m_dataForm->setRowVisible(m_timeUnit, !m_session.mapping.timeColumn.isEmpty());
    m_readNotes->setText(m_session.notes().join("\n"));

    const Specimen &s = m_session.specimen;
    m_id->setText(s.id);
    m_material->setText(s.material);
    m_shape->setCurrentIndex(int(s.shape));
    showShapeRows();
    showValue(m_width, s.width, 1e3);
    showValue(m_thickness, s.thickness, 1e3);
    showValue(m_diameter, s.diameter, 1e3);
    showValue(m_outer, s.outerDiameter, 1e3);
    showValue(m_inner, s.innerDiameter, 1e3);
    showValue(m_area, s.area, 1e6);
    showValue(m_gauge, s.gaugeLength, 1e3);
    showValue(m_span, m_session.fixture.span, 1e3);
    showValue(m_loadingSpan, m_session.fixture.loadingSpan, 1e3);
    select(m_deflectionAt, !m_session.fixture.deflectionAt ? QString()
                           : *m_session.fixture.deflectionAt == ms::core::Fixture::DeflectionAt::Midspan
                               ? QStringLiteral("mid-span")
                               : QStringLiteral("loading-points"));
    m_complianceFile->setText(tr("Machine compliance: %1")
                                  .arg(m_session.compliance().isEmpty()
                                           ? tr("none")
                                           : QFileInfo(m_session.compliance()).fileName()));

    m_profile->clear();
    m_profile->addItem(tr("Choose a procedure..."), QString());
    for (const QString &id : ms::core::shippedProfiles()) {
        const auto p = ms::core::loadProfile(id);
        m_profile->addItem(p.profile ? p.profile->displayName() : id, id);
    }
    if (!m_profileFile.isEmpty())
        m_profile->addItem(QFileInfo(m_profileFile).fileName() + tr(" (your profile)"),
                           m_profileFile);
    m_profile->addItem(tr("A profile file..."), QString::fromLatin1(kProfileFile));
    select(m_profile, m_session.profile);
    showShapeRows();

    // What the file said about itself, and what is wrong with it: once each.
    const QStringList notes = m_session.notes(), notices = m_session.notices();
    if (notes + notices != m_said) {
        m_said = notes + notices;
        for (const QString &n : notes)
            appendLine(m_messages, n, Tone::Detail);
        for (const QString &n : notices)
            appendLine(m_messages, n, Tone::Warning);
    }
    showNotices();
    showNotes();
    showWindowFields();
    m_updating = false;
}

void MainWindow::showShapeRows()
{
    const QString mode = m_session.mode();
    const bool bend = mode == "flexure";
    const bool four = m_session.fixtureKind() == "four-point";
    // A bend specimen is a rectangular beam; the shape is not a choice.
    if (bend && m_shape->currentIndex() != int(Specimen::Shape::Rectangular)) {
        const bool was = m_updating;
        m_updating = true;
        m_shape->setCurrentIndex(int(Specimen::Shape::Rectangular));
        m_updating = was;
    }
    const auto shape = Specimen::Shape(m_shape->currentIndex());
    const std::map<QWidget *, bool> rows{
        {m_shape, !bend},
        {m_width, shape == Specimen::Shape::Rectangular},
        {m_thickness, shape == Specimen::Shape::Rectangular},
        {m_diameter, !bend && shape == Specimen::Shape::Round},
        {m_outer, !bend && shape == Specimen::Shape::Tube},
        {m_inner, !bend && shape == Specimen::Shape::Tube},
        {m_area, !bend && shape == Specimen::Shape::GivenArea},
        {m_s0, !bend},
        {m_gauge, !bend},
        {m_span, bend},
        {m_loadingSpan, bend && four},
        {m_deflectionAt, bend && four}};
    for (const auto &[w, on] : rows)
        m_specForm->setRowVisible(w, on);

    // The words follow the mode: a bend test has a deflection, a
    // compression test a deformation measured over a length L0.
    const QString word = m_session.displacementWord();
    const QString Word = word.left(1).toUpper() + word.mid(1);
    if (auto *l = qobject_cast<QLabel *>(m_dataForm->labelForField(m_extColumn)))
        l->setText(tr("%1 column").arg(Word));
    if (auto *l = qobject_cast<QLabel *>(m_dataForm->labelForField(m_extUnit)))
        l->setText(tr("%1 unit").arg(Word));
    if (auto *l = qobject_cast<QLabel *>(m_specForm->labelForField(m_gauge)))
        l->setText(mode == "compression" ? tr("Height or gauge L0 (mm)")
                                         : tr("Gauge length Le (mm)"));
    // Compliance applies to a displacement in compression and bending.
    const bool curveMode = mode == "compression" || bend;
    m_dataForm->setRowVisible(m_complianceButton->parentWidget(), curveMode);
    m_dataForm->setRowVisible(m_complianceFile, curveMode);
}

void MainWindow::readInputs()
{
    if (m_updating)
        return;
    auto &m = m_session.mapping;
    m.forceColumn = m_forceColumn->currentData().toString();
    m.forceUnit = m_forceUnit->currentData().toString();
    m.extensionColumn = m_extColumn->currentData().toString();
    m.extensionUnit = m_extUnit->currentData().toString();
    m.timeColumn = m_timeColumn->currentData().toString();
    m.timeUnit = m_timeUnit->currentData().toString();
    m_dataForm->setRowVisible(m_timeUnit, !m.timeColumn.isEmpty());

    Specimen &s = m_session.specimen;
    s.id = m_id->text().trimmed();
    s.material = m_material->text().trimmed();
    s.shape = Specimen::Shape(m_shape->currentIndex());
    s.width = parsed(m_width, 1e-3);
    s.thickness = parsed(m_thickness, 1e-3);
    s.diameter = parsed(m_diameter, 1e-3);
    s.outerDiameter = parsed(m_outer, 1e-3);
    s.innerDiameter = parsed(m_inner, 1e-3);
    s.area = parsed(m_area, 1e-6);
    s.gaugeLength = parsed(m_gauge, 1e-3);
    auto &f = m_session.fixture;
    f.span = parsed(m_span, 1e-3);
    f.loadingSpan = parsed(m_loadingSpan, 1e-3);
    const QString at = m_deflectionAt->currentData().toString();
    f.deflectionAt = at == "mid-span"         ? std::optional(ms::core::Fixture::DeflectionAt::Midspan)
                     : at == "loading-points" ? std::optional(ms::core::Fixture::DeflectionAt::LoadingPoints)
                                              : std::nullopt;

    const QString p = m_profile->currentData().toString();
    if (p != QLatin1String(kProfileFile))
        m_session.profile = p;
    refresh();
}

void MainWindow::refresh()
{
    m_session.analyse();
    const ms::core::Step step = m_session.next();

    // The one field the next step is about is outlined.
    const std::map<QString, QWidget *> fields{
        {"fileSpecimen", m_fileSpecimen},
        {"forceColumn", m_forceColumn}, {"forceUnit", m_forceUnit},
        {"extensionColumn", m_extColumn}, {"extensionUnit", m_extUnit},
        {"timeColumn", m_timeColumn}, {"timeUnit", m_timeUnit},
        {"gaugeLength", m_gauge}, {"profile", m_profile}, {"span", m_span},
        {"loadingSpan", m_loadingSpan}, {"deflectionAt", m_deflectionAt},
        {"compliance", m_complianceButton}};
    for (const auto &[name, w] : fields)
        setWanted(w, name == step.field);
    // A missing dimension: every empty one of the shape's fields.
    for (QLineEdit *e : {m_width, m_thickness, m_diameter, m_outer, m_inner, m_area})
        setWanted(e, step.field == "specimen" && e->text().trimmed().isEmpty());

    const auto area = ms::core::crossSection(m_session.specimen);
    m_s0->setText(area.area ? QString::number(*area.area * 1e6, 'g', 8) + " mm2" : tr("-"));

    enableExports();
    m_clearReferences->setEnabled(!m_session.references.empty());
    m_windowRow->setVisible(m_session.analysis().has_value());
    m_noteButtons->setEnabled(m_session.analysis().has_value());
    showResults();
    showChart();
    enableExports();
    // The first results of a test come to the front; after that the user
    // decides which panel is there.
    if (m_session.analysis() && !m_hadAnalysis)
        m_resultsDock->raise();
    m_hadAnalysis = m_session.analysis().has_value();
    showTree();
    showNext();
}

// --- The outcome --------------------------------------------------------------

void MainWindow::showResults()
{
    const auto &a = m_session.analysis();
    m_emptyState->setVisible(!a);
    m_conformity->setVisible(bool(a));
    const bool wasUpdating = std::exchange(m_updating, true);
    const auto done = qScopeGuard([this, wasUpdating] { m_updating = wasUpdating; });
    m_reportedRow->setVisible(bool(a));
    m_reportedFrom->setText(m_session.reported.from);
    m_reportedInFile->setVisible(a && m_session.table()
                                 && !ms::core::reportedInFile(*m_session.table(), m_session.profile).values.empty());
    m_results->clearSpans();
    m_results->setRowCount(0);
    m_flags->clear();
    if (!a)
        return;

    const QJsonObject conf = a->doc.value("conformity").toObject();
    const QString title = a->profile.designation.isEmpty() ? a->profile.title
                                                           : a->profile.designation;
    QStringList reasons;
    for (const QJsonValue &r : conf.value("reasons").toArray()) {
        QString d = r.toObject().value("detail").toString();
        const QString marker = "standard's text: ";
        const int at = d.indexOf(marker);
        reasons << (at > 0 ? d.left(at + int(marker.size()) - 2) + "." : d);
    }
    const bool to = conf.value("status").toString() == "to-standard";
    m_conformity->setStyleSheet(
        QStringLiteral("QLabel#conformity { border-left: 4px solid %1; background: %2; padding: 8px; }")
            .arg(toneColor(to ? Tone::Done : Tone::Warning).name(), to ? "#eaf5ee" : "#fdf5e6"));
    m_conformity->setText(
        conf.value("status").toString() == "to-standard"
            ? tr("To the standard: %1.").arg(title)
            : tr("Aligned with %1, not to the standard. The results follow the procedure's "
                 "method, but:\n- %2")
                  .arg(title, reasons.join("\n- ")));

    for (const QJsonValue &v : a->doc.value("results").toArray()) {
        const QJsonObject r = v.toObject();
        const int row = m_results->rowCount();
        m_results->insertRow(row);
        const bool det = r.value("status").toString() == "determined";
        const QJsonObject rep = r.value("reported").toObject();
        const QString name = r.value("id").toString();
        auto *item = new QTableWidgetItem(name);
        item->setToolTip(r.value("name").toString());
        m_results->setItem(row, 0, item);
        m_results->setItem(row, 1, new QTableWidgetItem(det ? rep.value("value").toString() : "-"));
        m_results->setItem(row, 2, new QTableWidgetItem(det ? rep.value("unit").toString() : QString()));
        QStringList how{det ? r.value("name").toString()
                            : tr("not determined: %1").arg(r.value("reason").toString())};
        const QJsonObject c = ms::core::reportedFor(a->doc, name);
        QString typed;
        for (const auto &v : m_session.reported.values)
            if (v.result == name)
                typed = (v.value + " " + v.unit).trimmed();
        for (const QJsonValue &w : c.value("causes").toArray())
            how << w.toObject().value("detail").toString();
        if (c.contains("detail"))
            how << c.value("detail").toString();
        auto *reported = new QTableWidgetItem(typed);
        reported->setData(Qt::UserRole, name);
        reported->setToolTip(m_results->horizontalHeaderItem(ReportedColumn)->toolTip());
        m_results->setItem(row, ReportedColumn, reported);
        auto *is = new QTableWidgetItem(ms::core::differenceText(c));
        const QString status = c.value("status").toString();
        if (!status.isEmpty())
            is->setForeground(toneColor(status == "same" ? Tone::Done : Tone::Warning));
        m_results->setItem(row, DifferenceColumn, is);
        m_results->setItem(row, HowColumn, new QTableWidgetItem(how.join("\n")));
    }
    // The machine software's own results, below MatterSense's and set apart:
    // as written, not checked, not used.
    const QJsonArray own = a->doc.value("source_results").toArray();
    if (!own.isEmpty()) {
        const int head = m_results->rowCount();
        m_results->insertRow(head);
        auto *h = new QTableWidgetItem(
            tr("In the file, from its own software (as written; not MatterSense's, not checked):"));
        QFont f = h->font();
        f.setItalic(true);
        h->setFont(f);
        m_results->setItem(head, 0, h);
        m_results->setSpan(head, 0, 1, m_results->columnCount());
        for (const QJsonValue &v : own) {
            const QJsonObject r = v.toObject();
            const int row = m_results->rowCount();
            m_results->insertRow(row);
            m_results->setItem(row, 0, new QTableWidgetItem(r.value("name").toString()));
            m_results->setItem(row, 1, new QTableWidgetItem(r.value("value").toString()));
            m_results->setItem(row, 2, new QTableWidgetItem(r.value("unit").toString()));
            m_results->setItem(row, HowColumn, new QTableWidgetItem(r.value("table").toString() + tr(", row ")
                                                            + r.value("row").toString()));
        }
    }
    // A machine's own result names can be long: they wrap too, rather than
    // leave no room for the reasons.
    for (int row = 0; row < m_results->rowCount(); ++row)
        for (int c = 0; c < m_results->columnCount(); ++c) {
            if (!m_results->item(row, c))
                m_results->setItem(row, c, new QTableWidgetItem);
            QTableWidgetItem *i = m_results->item(row, c);
            if (c != ReportedColumn || i->data(Qt::UserRole).isNull())
                i->setFlags(i->flags() & ~Qt::ItemIsEditable);
        }
    for (int c = 0; c < HowColumn; ++c) {
        m_results->resizeColumnToContents(c);
        m_results->setColumnWidth(c, std::min(m_results->columnWidth(c), c == 0 ? 190 : 110));
    }
    m_results->resizeRowsToContents();

    QStringList flags;
    for (const QJsonValue &f : a->doc.value("flags").toArray())
        flags << "- " + f.toString();
    m_flags->setText(flags.isEmpty() ? QString() : tr("Flags:\n%1").arg(flags.join("\n")));
}

void MainWindow::showChart()
{
    const auto axes = [this] {
        auto *x = m_chartXY->GetAxis(vtkAxis::BOTTOM), *y = m_chartXY->GetAxis(vtkAxis::LEFT);
        return std::array<double, 4>{x->GetMinimum(), x->GetMaximum(), y->GetMinimum(), y->GetMaximum()};
    };
    const std::array<double, 4> before = axes();
    m_chartXY->ClearPlots();
    const QString mode = m_session.mode();
    m_chartXY->GetAxis(vtkAxis::BOTTOM)->SetTitle(mode == "flexure"       ? "Flexural strain (%)"
                                                  : mode == "compression" ? "Compressive strain (%)"
                                                                          : "Strain (%)");
    m_chartXY->GetAxis(vtkAxis::LEFT)->SetTitle(mode == "flexure"       ? "Flexural stress (MPa)"
                                                : mode == "compression" ? "Compressive stress (MPa)"
                                                                        : "Stress (MPa)");
    const auto &a = m_session.analysis();
    if (a) {
        vtkNew<vtkTable> curve;
        vtkNew<vtkDoubleArray> x, y;
        x->SetName("Strain (%)");
        y->SetName("Stress (MPa)");
        for (std::size_t i = 0; i < a->stress.size(); ++i) {
            const double e = a->strain[i] * 100.0;
            const double s = a->stress[i] * 1e-6;
            if (std::isfinite(e) && std::isfinite(s)) {
                x->InsertNextValue(e);
                y->InsertNextValue(s);
            }
        }
        // The regions the analysis found, shaded under the curve (drawn
        // first, so the curve lies on top); each in the legend.
        double top = 0;
        for (vtkIdType i = 0; i < y->GetNumberOfTuples(); ++i)
            top = std::max(top, y->GetValue(i));
        const std::map<QString, std::array<unsigned char, 3>> shade{
            {"toe", {150, 150, 150}},
            {"modulus-fit", {60, 150, 60}},
            {"uniform-elongation", {80, 130, 200}},
            {"necking", {210, 120, 40}},
            {"after-break", {120, 120, 120}}};
        for (const ms::core::Region &r : ms::core::analysisRegions(*a)) {
            vtkNew<vtkTable> t;
            vtkNew<vtkDoubleArray> rx, lo, hi;
            rx->SetName("x");
            lo->SetName("lo");
            hi->SetName(r.label.toUtf8().constData());
            // vtkPlotArea fills nothing between only two x values (it
            // draws an outline; seen with VTK 9.5): five points across.
            for (int k = 0; k <= 4; ++k) {
                rx->InsertNextValue((r.from + (r.to - r.from) * k / 4.0) * 100.0);
                lo->InsertNextValue(0.0);
                hi->InsertNextValue(top * 1.04);
            }
            t->AddColumn(rx);
            t->AddColumn(lo);
            t->AddColumn(hi);
            auto *area = vtkPlotArea::SafeDownCast(m_chartXY->AddPlot(vtkChart::AREA));
            area->SetInputData(t);
            area->SetInputArray(0, "x");
            area->SetInputArray(1, "lo");
            area->SetInputArray(2, r.label.toUtf8().constData());
            const auto c = shade.count(r.id) ? shade.at(r.id) : std::array<unsigned char, 3>{120, 120, 120};
            area->GetBrush()->SetColor(c[0], c[1], c[2], 50);
            area->GetPen()->SetColor(c[0], c[1], c[2], 0);
            area->SetLabel(r.label.toStdString());
        }

        curve->AddColumn(x);
        curve->AddColumn(y);
        vtkPlot *line = m_chartXY->AddPlot(vtkChart::LINE);
        line->SetInputData(curve, 0, 1);
        line->SetColor(ember.red(), ember.green(), ember.blue(), 255);  // a measured curve
        line->SetWidth(2.0);
        line->SetLabel("Curve");

        // Reference curves (from PlotTracer): dashed, named, never analysed.
        const unsigned char refColour[3][3] = {{70, 85, 105}, {30, 130, 110}, {160, 110, 20}};
        for (std::size_t k = 0; k < m_session.references.size(); ++k) {
            const ms::core::ReferenceCurve &r = m_session.references[k];
            vtkNew<vtkTable> rt;
            vtkNew<vtkDoubleArray> rx, ry;
            rx->SetName("x");
            const std::string label = (r.shownName() + tr(" (reference)")).toStdString();
            ry->SetName(label.c_str());
            for (std::size_t i = 0; i < r.strain.size(); ++i) {
                rx->InsertNextValue(r.strain[i] * 100.0);
                ry->InsertNextValue(r.stress[i] * 1e-6);
            }
            rt->AddColumn(rx);
            rt->AddColumn(ry);
            vtkPlot *rp = m_chartXY->AddPlot(vtkChart::LINE);
            rp->SetInputData(rt, 0, 1);
            const auto &c = refColour[k % 3];
            rp->SetColor(c[0], c[1], c[2], 255);
            rp->SetWidth(1.5);
            rp->GetPen()->SetLineType(vtkPen::DASH_DOT_LINE);
            rp->SetLabel(label);
        }

        // The modulus line, from zero stress to near the top of the curve.
        for (const auto &pr : a->profile.results) {
            if (pr.primitive != "linear-fit" && pr.primitive != "max-slope")
                continue;
            const auto it = a->result.results.find(pr.key.toStdString());
            if (it == a->result.results.end() || !it->second.determined || !it->second.fit)
                continue;
            const auto &f = *it->second.fit;
            double top = 0;
            for (vtkIdType i = 0; i < y->GetNumberOfTuples(); ++i)
                top = std::max(top, y->GetValue(i));
            vtkNew<vtkTable> el;
            vtkNew<vtkDoubleArray> ex, ey;
            ex->SetName("x");
            ey->SetName(pr.id.toUtf8().constData());
            for (double s : {0.0, 0.9 * top}) {
                ex->InsertNextValue((s * 1e6 - f.intercept) / f.slope * 100.0);
                ey->InsertNextValue(s);
            }
            el->AddColumn(ex);
            el->AddColumn(ey);
            vtkPlot *p = m_chartXY->AddPlot(vtkChart::LINE);
            p->SetInputData(el, 0, 1);
            p->SetColor(150, 150, 150, 255);
            p->GetPen()->SetLineType(vtkPen::DASH_LINE);
            p->SetLabel(QString("Elastic line (%1)").arg(pr.id).toStdString());
            break;
        }

        // Each stress result where the engine found it on the curve.
        int markerIndex = 0;
        for (const auto &pr : a->profile.results) {
            const auto it = a->result.results.find(pr.key.toStdString());
            if (it == a->result.results.end() || !it->second.determined || it->second.unit != "Pa"
                || !it->second.point || it->second.fit)
                continue;
            // The colour is the result's whether or not it is drawn.
            const int color = markerIndex++;
            // Found where there is no strain (after the extensometer came
            // off): no place on the curve, so no entry in the legend either.
            if (!std::isfinite(it->second.point->x))
                continue;
            vtkNew<vtkTable> pt;
            vtkNew<vtkDoubleArray> px, py;
            px->SetName("x");
            py->SetName(pr.id.toUtf8().constData());
            px->InsertNextValue(it->second.point->x * 100.0);  // already a strain
            py->InsertNextValue(it->second.point->y * 1e-6);
            pt->AddColumn(px);
            pt->AddColumn(py);
            auto *p = vtkPlotPoints::SafeDownCast(m_chartXY->AddPlot(vtkChart::POINTS));
            p->SetInputData(pt, 0, 1);
            // Fixed colours, in result order: a figure's colours must not
            // depend on what else is drawn (a reference curve shifted VTK's
            // automatic cycle).
            static const unsigned char marker[6][3] = {{26, 95, 180},   {30, 125, 65},
                                                       {120, 60, 160},  {190, 35, 35},
                                                       {0, 125, 135},   {90, 90, 90}};
            const auto &mc = marker[color % 6];
            p->SetColor(mc[0], mc[1], mc[2], 255);
            p->SetMarkerStyle(vtkPlotPoints::CIRCLE);
            p->SetMarkerSize(9);
            p->SetLabel(pr.id.toStdString());
        }
    }
    // Labels at the results, the user's notes, and the modulus window's
    // edges, drawn over the plots by the chart item.
    std::vector<AnnotatedChart::Text> labels, points;
    std::vector<AnnotatedChart::Span> spans;
    std::optional<std::pair<double, double>> window;
    if (a) {
        for (const ms::core::PointLabel &l : ms::core::resultLabels(*a))
            labels.push_back({l.strain * 100.0, l.stress * 1e-6, l.text.toStdString()});
        for (const ms::core::CurveNote &n : m_session.curveNotes) {
            if (n.to) {
                spans.push_back({n.from * 100.0, *n.to * 100.0, n.text.toStdString()});
            } else if (const auto y = ms::core::stressAtStrain(*a, n.from)) {
                points.push_back({n.from * 100.0, *y * 1e-6, n.text.toStdString()});
            }
        }
        for (const ms::core::Region &r : ms::core::analysisRegions(*a))
            if (r.id == "modulus-fit")
                window = std::make_pair(r.from * 100.0, r.to * 100.0);
        // A window the user set is shown as set, not as the samples in it.
        if (m_session.modulusWindow)
            window = std::make_pair(m_session.modulusWindow->first * 100.0,
                                    m_session.modulusWindow->second * 100.0);
    }
    m_chartXY->setLabels(labels);
    m_chartXY->setNotes(points, spans);
    m_chartXY->setModulusWindow(window);
    // The same curve drawn again (a note, another modulus window): where the
    // user zoomed to is kept. Another curve is shown whole.
    std::array<double, 3> drawn{};
    if (a && !a->strain.empty())
        drawn = {double(a->strain.size()), a->strain.back(), a->stress.back()};
    const bool zoomed = a && drawn == m_drawn && before != m_whole;
    m_drawn = drawn;
    showWholeCurve();
    if (zoomed) {
        setAxes(before);
        if (m_chart->isVisible())
            m_chart->renderWindow()->Render();
    }
}

void MainWindow::setAxes(const std::array<double, 4> &range)
{
    m_chartXY->GetAxis(vtkAxis::BOTTOM)->SetRange(range[0], range[1]);
    m_chartXY->GetAxis(vtkAxis::LEFT)->SetRange(range[2], range[3]);
    m_chartXY->GetScene()->SetDirty(true);
}

void MainWindow::showWholeCurve()
{
    m_chartXY->RecalculateBounds();
    if (m_chart->isVisible())
        m_chart->renderWindow()->Render();
    auto *x = m_chartXY->GetAxis(vtkAxis::BOTTOM), *y = m_chartXY->GetAxis(vtkAxis::LEFT);
    m_whole = {x->GetMinimum(), x->GetMaximum(), y->GetMinimum(), y->GetMaximum()};
}

void MainWindow::zoomToWindow()
{
    const auto &a = m_session.analysis();
    const auto &w = m_chartXY->modulusWindow();
    if (!a || !w)
        return;
    // From zero to half as far again as the window ends, and as high as the
    // curve gets there.
    const double end = w->second * 1.5;
    double top = 0;
    for (std::size_t i = 0; i < a->strain.size(); ++i)
        if (std::isfinite(a->strain[i]) && std::isfinite(a->stress[i]) && a->strain[i] * 100.0 <= end)
            top = std::max(top, a->stress[i] * 1e-6);
    if (!(end > 0 && top > 0))
        return;
    setAxes({0.0, end, 0.0, top * 1.1});
    m_chart->renderWindow()->Render();
}

QByteArray MainWindow::chartSvg(QString *error) const
{
    return ms::gui::chartSvg(m_chart->renderWindow(), error);
}

// --- Notes on the curve and the modulus window ----------------------------------

void MainWindow::showNotes()
{
    const QSignalBlocker block(m_notesTable);
    const auto &notes = m_session.curveNotes;
    m_notesTable->setRowCount(int(notes.size()));
    for (int i = 0; i < int(notes.size()); ++i) {
        m_notesTable->setItem(i, 0, new QTableWidgetItem(QString::number(notes[i].from * 100.0, 'g', 6)));
        m_notesTable->setItem(i, 1, new QTableWidgetItem(
                                        notes[i].to ? QString::number(*notes[i].to * 100.0, 'g', 6)
                                                    : QString()));
        m_notesTable->setItem(i, 2, new QTableWidgetItem(notes[i].text));
    }
}

void MainWindow::readNotes()
{
    std::vector<ms::core::CurveNote> notes;
    for (int i = 0; i < m_notesTable->rowCount(); ++i) {
        auto text = [&](int c) { return m_notesTable->item(i, c) ? m_notesTable->item(i, c)->text().trimmed() : QString(); };
        bool ok = false;
        const double from = QString(text(0)).replace(',', '.').toDouble(&ok) / 100.0;
        if (!ok)
            continue;  // a row being typed; kept in the table, not yet drawn
        ms::core::CurveNote n{from, std::nullopt, text(2)};
        bool ok2 = false;
        const double to = QString(text(1)).replace(',', '.').toDouble(&ok2) / 100.0;
        if (ok2 && to > from)
            n.to = to;
        notes.push_back(n);
    }
    m_session.curveNotes = notes;
    showChart();
    showTree();
}

void MainWindow::addNote(bool span)
{
    const auto &a = m_session.analysis();
    if (!a)
        return;
    // Start the note in the middle of the curve; the user moves it by
    // typing the strain.
    double lo = 0, hi = 0;
    for (double e : a->strain)
        if (std::isfinite(e))
            hi = std::max(hi, e);
    const double mid = (lo + hi) / 2.0;
    m_session.curveNotes.push_back(span ? ms::core::CurveNote{mid - hi / 10.0, mid + hi / 10.0, tr("span")}
                                        : ms::core::CurveNote{mid, std::nullopt, tr("note")});
    showNotes();
    showChart();
    showTree();
    m_notesDock->show();
    m_notesDock->raise();
    m_notesTable->setCurrentCell(int(m_session.curveNotes.size()) - 1, 2);
    m_notesTable->editItem(m_notesTable->currentItem());
}

void MainWindow::showWindowFields()
{
    const auto &w = m_session.modulusWindow;
    m_windowFrom->setText(w ? QString::number(w->first * 100.0, 'g', 6) : QString());
    m_windowTo->setText(w ? QString::number(w->second * 100.0, 'g', 6) : QString());
    // Empty fields: the procedure's own window is used.
    m_windowReset->setEnabled(w.has_value());
}

void MainWindow::readWindowFields()
{
    const auto from = parsed(m_windowFrom, 0.01), to = parsed(m_windowTo, 0.01);
    if (from && to)
        m_session.modulusWindow = std::make_pair(*from, *to);
    else if (m_windowFrom->text().trimmed().isEmpty() && m_windowTo->text().trimmed().isEmpty())
        m_session.modulusWindow.reset();
    else
        return;  // half typed
    m_windowReset->setEnabled(m_session.modulusWindow.has_value());
    refresh();
}

// --- Actions --------------------------------------------------------------------

void MainWindow::openData()
{
    const QString path = chooseFile(false, tr("Open a machine export"),
                                    tr("Machine exports (*.csv *.txt *.tsv *.dat *.raw);;All files (*)"), {});
    if (path.isEmpty())
        return;
    // An instrument's DMTA export is known by its columns.
    if (QFile f(path); f.open(QIODevice::ReadOnly) && ms::core::looksLikeDmta(f.readAll())) {
        openDmtaFiles({path});
        return;
    }
    const QString err = m_session.openData(path);
    if (!err.isEmpty()) {
        say(tr("%1 could not be opened: %2").arg(QFileInfo(path).fileName(), err), Tone::Problem);
        return;
    }
    m_messagesDock->raise();
    m_hadAnalysis = false;  // another test: its results come to the front
    m_followed = nullptr;   // and Properties go where its next step is
    m_center->setCurrentIndex(0);
    m_resultPages->setCurrentIndex(0);
    m_dmtaLast = false;
    m_units->setText(tr("strain in %, stress in MPa"));
    m_problem.clear();
    say(tr("Opened %1").arg(QFileInfo(path).fileName()), Tone::Normal);  // not over the next step
    showSession();
    refresh();
}

void MainWindow::openRecord()
{
    const QString path = chooseFile(false, tr("Open a MatterSense record"),
                                    tr("MatterSense records (manifest.msrec)"), {});
    if (path.isEmpty())
        return;
    const QString err = m_session.openRecord(path);
    if (!err.isEmpty()) {
        say(tr("The record could not be opened: %1").arg(err), Tone::Problem);
        return;
    }
    m_messagesDock->raise();
    m_hadAnalysis = false;
    m_followed = nullptr;   // and Properties go where its next step is
    m_center->setCurrentIndex(0);
    m_problem.clear();
    say(tr("Opened the record %1").arg(QFileInfo(m_session.recordDir()).fileName()), Tone::Normal);  // not over the next step
    showSession();
    refresh();
}

void MainWindow::saveRecord()
{
    if (!m_session.analysis())
        return;
    const QString suggested = m_session.specimen.id.isEmpty() ? QStringLiteral("record")
                                                              : m_session.specimen.id;
    const QString dir = chooseFile(true, tr("Save the test record as a new folder"),
                                   tr("MatterSense record folder (*)"), suggested);
    if (dir.isEmpty())
        return;
    const QString err = m_session.saveRecord(dir);
    if (!err.isEmpty()) {
        say(tr("The record was not saved: %1").arg(err), Tone::Problem);
        return;
    }
    say(tr("Record saved in %1").arg(dir), Tone::Done);
}

void MainWindow::exportReport()
{
    const auto &a = m_session.analysis();
    if (onDmta() ? !m_dmta->ready() : !a)
        return;
    const QString suggested = (onDmta() ? m_dmta->baseName()
                               : m_session.specimen.id.isEmpty() ? QStringLiteral("report")
                                                                 : m_session.specimen.id)
                              + ".pdf";
    const auto html = [&](const QString &chart) {
        return onDmta() ? m_dmta->reportHtml(chart)
                        : ms::core::reportHtml(a->doc, m_session.specimen, chart, m_session.fixture);
    };
    QString path = chooseFile(true, tr("Export the report"), tr("PDF (*.pdf);;HTML (*.html)"),
                              suggested);
    if (path.isEmpty())
        return;
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix != "pdf" && suffix != "html" && suffix != "htm")
        path += ".pdf";

    QString error;
    if (path.endsWith(".pdf", Qt::CaseInsensitive)) {
        // The chart is drawn from its SVG, so it stays vector in the PDF.
        QTextDocument doc;
        const QByteArray svg = onDmta() ? m_dmta->chartSvg(nullptr) : chartSvg();
        if (!svg.isEmpty())
            ms::gui::drawImageAsSvg(&doc, QStringLiteral("chart.svg"), svg);
        doc.setHtml(html(svg.isEmpty() ? QString() : QStringLiteral("chart.svg")));
        QPdfWriter pdf(path);
        pdf.setPageSize(QPageSize(QPageSize::A4));
        pdf.setTitle(onDmta() ? tr("DMTA test %1").arg(m_dmta->baseName()) : tr("%1 test %2")
                         .arg(a->profile.mode == "flexure"       ? tr("Flexural")
                              : a->profile.mode == "compression" ? tr("Compression")
                                                                 : tr("Tensile"),
                              m_session.specimen.id));
        pdf.setCreator(ms::core::applicationName() + " " + ms::core::applicationVersion());
        doc.print(&pdf);
        if (!QFileInfo(path).exists() || QFileInfo(path).size() == 0)
            error = tr("the PDF could not be written");
    } else {
        QFile f(path);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        {
            const QByteArray svg = onDmta() ? m_dmta->chartSvg(nullptr) : chartSvg();
            const QString src = svg.isEmpty() ? QString()
                                              : "data:image/svg+xml;base64,"
                                                    + QString::fromLatin1(svg.toBase64());
            f.write(html(src).toUtf8());
        }
        else
            error = f.errorString();
    }
    if (!error.isEmpty()) {
        say(tr("The report was not written: %1").arg(error), Tone::Problem);
        return;
    }
    say(tr("Report written to %1").arg(path), Tone::Done);
}

void MainWindow::showMethods()
{
    QDialog dlg(this);
    dlg.setObjectName(QStringLiteral("methodsDialog"));
    dlg.setWindowTitle(tr("Methods text for a paper"));
    auto *box = new QVBoxLayout(&dlg);
    auto *text = new QPlainTextEdit(ms::core::methodsText(m_session));
    text->setReadOnly(true);
    box->addWidget(text);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    QPushButton *copy = buttons->addButton(tr("Copy"), QDialogButtonBox::ActionRole);
    copy->setDefault(true);
    connect(copy, &QPushButton::clicked, &dlg, [this, text, &dlg] {
        QApplication::clipboard()->setText(text->toPlainText());
        say(tr("The methods text is copied: paste it into your paper."), Tone::Done);
        dlg.accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    box->addWidget(buttons);
    dlg.resize(620, 420);
    dlg.exec();
}

void MainWindow::exportChart()
{
    if (onDmta() ? !m_dmta->ready() : !m_session.analysis())
        return;
    const QString base = onDmta() ? m_dmta->baseName()
                         : m_session.specimen.id.isEmpty() ? QStringLiteral("chart")
                                                           : m_session.specimen.id;
    QString path = chooseFile(true, tr("Export the chart"),
                              tr("SVG, vector (*.svg);;PDF, vector (*.pdf);;PNG (*.png)"),
                              base + ".svg");
    if (path.isEmpty())
        return;
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix != "svg" && suffix != "pdf" && suffix != "png")
        path += ".svg";
    QString error;
    const QByteArray svg = onDmta() ? m_dmta->chartSvg(&error) : chartSvg(&error);
    if (error.isEmpty())
        error = ms::gui::writeChart(svg, path);
    if (!error.isEmpty()) {
        say(tr("The chart was not exported: %1").arg(error), Tone::Problem);
        return;
    }
    say(tr("Chart written to %1").arg(path), Tone::Done);
}

// --- DMTA -------------------------------------------------------------------------------

void MainWindow::openDmta()
{
    const QStringList paths = chooseFiles(tr("Open a DMTA test: one file, or one for each temperature"),
                                          tr("DMTA exports (*.csv *.txt *.tsv *.dat);;All files (*)"));
    if (!paths.isEmpty())
        openDmtaFiles(paths);
}

void MainWindow::openDmtaFiles(const QStringList &paths)
{
    if (const QString why = m_dmta->open(paths); !why.isEmpty()) {
        say(tr("The DMTA test could not be opened: %1").arg(why), Tone::Problem);
        return;
    }
    m_problem.clear();
    m_messagesDock->raise();
    say(tr("Opened %1").arg(m_dmta->fileName()), Tone::Normal);
    for (const QString &n : m_dmta->notes())
        appendLine(m_messages, n, Tone::Detail);
    showDmta();
}

void MainWindow::showDmta()
{
    m_tree->setCurrentItem(m_dmtaRow);
    openRow(m_dmtaRow);
}

void MainWindow::showDmtaRow()
{
    static const QIcon base = icon("msDmta"), value = icon("pqPointData");
    static const QIcon none(value.pixmap(QSize(20, 20), 1.0, QIcon::Disabled));
    const QString file = m_dmta->fileName();
    m_dmtaRow->setIcon(0, m_dmta->ready() ? marked(base, toneColor(Tone::Done))
                          : file.isEmpty() ? base : marked(base, toneColor(Tone::Warning)));
    m_dmtaRow->setText(1, file);
    m_dmtaRow->setToolTip(0, file.isEmpty() ? tr("Stiffness, damping and glass transition against temperature")
                                            : m_dmta->ready() ? tr("Done: %1").arg(file) : tr("Missing: %1").arg(m_dmta->next()));
    std::vector<Row> rows;
    int i = 0;
    for (const ms::core::DmtaLine &l : m_dmta->lines()) {
        const bool found = !l.value.isEmpty();
        rows.push_back({l.id, found ? (l.value + " " + l.unit).trimmed() : tr("not determined"), l.name + ": " + l.how,
                        found ? value : none, i++});
    }
    setRows(m_dmtaRow, rows);
}

bool MainWindow::onDmta() const { return m_dmtaLast; }

void MainWindow::enableExports()
{
    const bool tested = m_session.analysis().has_value();
    const bool any = onDmta() ? m_dmta->ready() : tested;
    for (QAction *a : {m_exportReport, m_exportChart, m_exportCurveCsv})
        a->setEnabled(any);
    for (QAction *a : {m_saveRecord, m_methods, m_exportVtp, m_exportPmd, m_wholeCurve})
        a->setEnabled(tested && !onDmta());
    m_zoomToWindow->setEnabled(!onDmta() && m_chartXY->modulusWindow().has_value());
}

// --- The material card --------------------------------------------------------------

void MainWindow::showCard()
{
    m_tree->setCurrentItem(m_cardRow);
    openRow(m_cardRow);
}

void MainWindow::showNext()
{
    const ms::core::Step step = m_session.next();
    if (m_center->currentWidget() == m_cardView)
        m_next->say(m_cardView->isEmpty()
                        ? tr("Type what you know about the material, or take it from a test. Nothing is required.")
                        : ms::core::cardReadiness(m_cardView->card()));
    else if (m_center->currentWidget() == m_dmta)
        m_next->say(m_dmta->next());
    else
        m_next->say(step.ready ? step.text : tr("Next: %1").arg(step.text));
}

void MainWindow::cardEdited()
{
    m_cardUnsaved = !m_cardView->isEmpty();
    // What kept the card from being saved is put right: no longer said.
    if (!m_cardProblem.isEmpty() && m_cardView->problem().isEmpty()) {
        if (m_problem == m_cardProblem)
            m_problem.clear();
        m_cardProblem.clear();
        showNotices();
    }
    showCardRow();
    showNext();
}

void MainWindow::showCardRow()
{
    static const QIcon card = icon("msCard"), value = icon("pqPointData");
    static const QIcon none(value.pixmap(QSize(20, 20), 1.0, QIcon::Disabled));
    const bool empty = m_cardView->isEmpty();
    const bool tested = m_session.analysis().has_value() || m_dmta->ready();
    const QString name = m_cardView->card().name();
    m_cardRow->setIcon(0, empty ? card : marked(card, toneColor(m_cardUnsaved ? Tone::Warning : Tone::Done)));
    m_cardRow->setText(1, empty ? QString() : name.isEmpty() ? tr("no name yet") : name);
    m_cardRow->setToolTip(0, empty           ? tr("Make a material card, by hand or from a test")
                             : m_cardUnsaved ? tr("Not saved since the last change")
                                             : tr("Saved in %1").arg(m_cardPath));
    std::vector<Row> rows;
    for (const auto &[group, n] : m_cardView->groups())
        rows.push_back({group, n == 0 ? QString() : n == 1 ? tr("1 value") : tr("%1 values").arg(n), {}, n ? value : none});
    setRows(m_cardRow, rows);
    m_cardView->setCanTake(tested, tested ? tr("Fill in what this test measured")
                                          : tr("Open a test first: tension, compression, bending or DMTA"));
    m_takeFromTest->setEnabled(tested);
    m_saveCard->setEnabled(!empty || tested);
}

bool MainWindow::mayLeaveCard()
{
    if (!m_cardUnsaved)
        return true;
    const auto answer = QMessageBox::question(
        this, tr("Material card"), tr("The material card has changes that are not saved. Save them?"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    return answer == QMessageBox::Discard || (answer == QMessageBox::Save && saveCard());
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (mayLeaveCard())
        event->accept();
    else
        event->ignore();
}

void MainWindow::newCard()
{
    if (!mayLeaveCard())
        return;
    m_cardPath.clear();
    m_cardView->setCard({});
    m_cardUnsaved = false;
    showCardRow();
    showCard();
}

void MainWindow::openCard()
{
    if (!mayLeaveCard())
        return;
    const QString path = chooseFile(false, tr("Open a material card"), tr("FreeCAD material cards (*.FCMat)"), {});
    if (path.isEmpty())
        return;
    const ms::core::CardOrError r = ms::core::readCard(path);
    if (!r.card) {
        say(r.error, Tone::Problem);
        return;
    }
    m_cardView->setCard(*r.card);
    m_cardPath = path;
    m_cardUnsaved = false;
    showCardRow();
    showCard();
    say(tr("Opened %1").arg(QFileInfo(path).fileName()), Tone::Done);
}

bool MainWindow::saveCard()
{
    // With nothing on the card yet, a test fills it: one step from an
    // analysed test to its card.
    ms::core::MaterialCard card = m_cardView->card();
    if (m_cardView->isEmpty() && m_session.analysis())
        ms::core::putOnCard(card, ms::core::takeFromTest(*m_session.analysis(), m_session.specimen,
                                                         m_session.fixture, std::nullopt));
    if (const QString why = m_cardView->problem(); !why.isEmpty()) {
        say(tr("The card was not saved: %1.").arg(why), Tone::Problem);
        m_cardProblem = m_problem;
        showCard();
        return false;
    }
    QString suggested = card.name().isEmpty() ? QStringLiteral("material") : card.name();
    suggested.replace(QRegularExpression(R"([/\\:*?"<>|\n]+)"), "-");
    QString path = chooseFile(true, tr("Save the material card"), tr("FreeCAD material card (*.FCMat)"),
                              m_cardPath.isEmpty() ? suggested + ".FCMat" : m_cardPath);
    if (path.isEmpty())
        return false;
    if (path.endsWith(".FCMat", Qt::CaseInsensitive))
        path.chop(6);
    // Saved under another name it is another card, and FreeCAD tells cards
    // apart by their id.
    const QString file = path + ".FCMat";
    if (card.uuid.isEmpty() || (!m_cardPath.isEmpty() && QFileInfo(file) != QFileInfo(m_cardPath)))
        card.uuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const ms::core::CardFiles files = ms::core::saveCard(card, path);
    if (!files.error.isEmpty()) {
        say(tr("The card was not saved: %1.").arg(files.error), Tone::Problem);
        return false;
    }
    // The file is now what the card stands on; what was typed stays as typed.
    if (QFile f(file); f.open(QIODevice::ReadOnly))
        card.original = f.readAll();
    m_cardView->setCard(card);
    m_cardPath = file;
    m_cardUnsaved = false;
    showCardRow();
    showNext();
    say(tr("Card written in %1: %2").arg(QFileInfo(path).absolutePath(), files.written.join(", ")), Tone::Done);
    return true;
}

void MainWindow::takeFromTest()
{
    // The test looked at last, or the only one there is.
    const auto &a = m_session.analysis();
    const bool dmta = m_dmta->ready() && (m_dmtaLast || !a);
    if (!a && !dmta)
        return;
    ms::core::MaterialCard card = m_cardView->card();
    const ms::core::TakenFromTest taken =
        dmta ? m_dmta->taken(card.si("PoissonRatio"))
             : ms::core::takeFromTest(*a, m_session.specimen, m_session.fixture, card.si("PoissonRatio"));
    const QStringList replaced = ms::core::wouldReplace(card, taken);
    const QString curve = QStringLiteral("PlasticCurve");

    QDialog dlg(this);
    dlg.setWindowTitle(tr("Take from this test"));
    auto *v = new QVBoxLayout(&dlg);
    v->addWidget(new QLabel(tr("Choose what goes on the material card. A value that is there already is only "
                               "replaced if you tick it.")));
    auto *list = new QTreeWidget;
    list->setRootIsDecorated(false);
    list->setHeaderLabels({tr("Property"), tr("From this test"), tr("On the card now"), tr("How")});
    v->addWidget(list, 1);
    const auto add = [&](const QString &key, const QString &label, const QString &value, const QString &now,
                         const QString &how) {
        auto *i = new QTreeWidgetItem(list, {label, value, now, how});
        i->setData(0, Qt::UserRole, key);
        i->setCheckState(0, replaced.contains(key) ? Qt::Unchecked : Qt::Checked);
        i->setToolTip(3, how);
    };
    for (const ms::core::CardProperty &p : ms::core::cardProperties()) {
        const auto it = taken.values.find(p.key);
        if (it == taken.values.end() || p.text)
            continue;
        const auto now = card.values.find(p.key);
        add(p.key, p.label, it->second.value + " " + it->second.unit,
            now == card.values.end() ? QString() : now->second.value + " " + now->second.unit, it->second.source.text);
    }
    if (!taken.plastic.points.empty())
        add(curve, tr("Plastic curve"), tr("%1 points").arg(taken.plastic.points.size()),
            card.plastic.points.empty() ? QString() : tr("%1 points").arg(card.plastic.points.size()),
            taken.plasticSource.text);
    if (!taken.elastic.empty())
        add(QStringLiteral("ElasticProperties"), tr("Stiffness by temperature"),
            tr("%1 to %2 °C, %3 values").arg(taken.elastic.front().kelvin - 273.15).arg(taken.elastic.back().kelvin - 273.15).arg(taken.elastic.size()),
            card.elastic.empty() ? QString() : tr("%1 values").arg(card.elastic.size()), taken.elasticSource.text);
    for (int c = 0; c < 3; ++c)
        list->resizeColumnToContents(c);
    auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    v->addWidget(box);
    applyLook(&dlg);
    dlg.resize(820, 340);
    if (dlg.exec() != QDialog::Accepted)
        return;
    QStringList keep;
    int took = 0;
    for (int i = 0; i < list->topLevelItemCount(); ++i) {
        if (list->topLevelItem(i)->checkState(0) == Qt::Checked)
            ++took;
        else
            keep << list->topLevelItem(i)->data(0, Qt::UserRole).toString();
    }
    if (took == 0)
        return;
    ms::core::putOnCard(card, taken, keep);
    m_cardView->setCard(card);
    showCard();
    say(took == 1 ? tr("1 value taken from this test") : tr("%1 values taken from this test").arg(took), Tone::Done);
}

void MainWindow::weighDensity()
{
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Density by weighing"));
    auto *form = new QFormLayout(&dlg);
    auto *how = wrapped(tr("Weigh the piece dry, then hanging in water on a thin thread, with no air bubbles on "
                           "it. It must not soak up water or float."), "weighHow");
    form->addRow(how);
    auto *air = new QLineEdit, *water = new QLineEdit, *temperature = new QLineEdit(QStringLiteral("20"));
    form->addRow(tr("In air (g)"), air);
    form->addRow(tr("In water (g)"), water);
    form->addRow(tr("Water temperature (°C)"), temperature);
    auto *result = new QLabel(tr("-"));
    result->setObjectName(QStringLiteral("weighResult"));
    form->addRow(tr("Density"), result);
    auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(box);
    std::optional<double> density;
    const auto work = [&] {
        const auto a = parsed(air, 1e-3), w = parsed(water, 1e-3), t = parsed(temperature, 1);
        density = a && w && t ? ms::core::densityByWeighing(*a, *w, *t) : std::nullopt;
        result->setText(density                 ? QString::number(*density * 1e-3, 'f', 3) + " g/cm^3"
                        : a && w && !(*w < *a)  ? tr("It must weigh less in water than in air")
                        : t && (*t < 0 || *t > 40) ? tr("Use water between 0 and 40 °C")
                                                : tr("-"));
        box->button(QDialogButtonBox::Ok)->setEnabled(density.has_value());
    };
    for (QLineEdit *e : {air, water, temperature})
        connect(e, &QLineEdit::textChanged, &dlg, work);
    work();
    applyLook(&dlg);
    dlg.setMinimumWidth(420);
    if (dlg.exec() != QDialog::Accepted || !density)
        return;
    ms::core::MaterialCard card = m_cardView->card();
    ms::core::setCardValue(card, "Density", QString::number(*density * 1e-3, 'f', 3), "g/cm^3",
                           {"measured", tr("weighed %1 g in air, %2 g in water at %3 °C")
                                            .arg(air->text().trimmed(), water->text().trimmed(),
                                                 temperature->text().trimmed())});
    m_cardView->setCard(card);
    showCard();
}

void MainWindow::readCurveFile()
{
    const QString path = chooseFile(false, tr("Read a plastic curve"),
                                    tr("Curves (*.inp *.csv *.txt *.tsv *.dat);;All files (*)"), {});
    if (path.isEmpty())
        return;
    QFile f(path);
    const ms::core::Hardening h = f.open(QIODevice::ReadOnly) ? ms::core::parsePlastic(QString::fromUtf8(f.readAll()))
                                                              : ms::core::Hardening{{}, {}, {}, tr("cannot open it")};
    if (!h.error.isEmpty()) {
        say(tr("No curve was read from %1: %2.").arg(QFileInfo(path).fileName(), h.error), Tone::Problem);
        return;
    }
    ms::core::MaterialCard card = m_cardView->card();
    card.plastic = h;
    card.plasticSource = {"note", tr("from %1").arg(QFileInfo(path).fileName())};
    m_cardView->setCard(card);
    say(tr("%1 points read from %2").arg(h.points.size()).arg(QFileInfo(path).fileName()), Tone::Done);
}

void MainWindow::exportVtp()
{
    const auto &a = m_session.analysis();
    if (!a)
        return;
    const QString base = m_session.specimen.id.isEmpty() ? QStringLiteral("curve")
                                                         : m_session.specimen.id;
    QString path = chooseFile(true, tr("Export the curve as VTK PolyData"),
                              tr("VTK PolyData (*.vtp)"), base + ".vtp");
    if (path.isEmpty())
        return;
    if (!path.endsWith(".vtp", Qt::CaseInsensitive))
        path += ".vtp";
    QFile f(path);
    const QByteArray bytes = ms::core::curveVtp(*a).toUtf8();
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(bytes) != bytes.size()) {
        say(tr("The curve was not exported: cannot write %1").arg(path), Tone::Problem);
        return;
    }
    say(tr("Curve written to %1").arg(path), Tone::Done);
}

void MainWindow::exportCurveCsv()
{
    const auto &a = m_session.analysis();
    if (onDmta() ? !m_dmta->ready() : !a)
        return;
    const QString base = onDmta() ? m_dmta->baseName()
                         : m_session.specimen.id.isEmpty() ? QStringLiteral("curve")
                                                           : m_session.specimen.id;
    QString path = chooseFile(true, tr("Export the curve as CSV"), tr("CSV (*.csv)"),
                              base + "-curve.csv");
    if (path.isEmpty())
        return;
    if (!path.endsWith(".csv", Qt::CaseInsensitive))
        path += ".csv";
    QFile f(path);
    const QByteArray bytes = (onDmta() ? m_dmta->csv(m_prefs.csv) : ms::core::curveCsv(*a, m_prefs.csv)).toUtf8();
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(bytes) != bytes.size()) {
        say(tr("The curve was not exported: cannot write %1").arg(path), Tone::Problem);
        return;
    }
    // The style is said where the file is written, with where to change it.
    say(tr("Curve written to %1, with %2 (File > Options)")
                                 .arg(path, ms::core::csvFormatInWords(m_prefs.csv)), Tone::Done);
}

void MainWindow::showOptions()
{
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Options"));
    auto *v = new QVBoxLayout(&dlg);
    auto *group = new QGroupBox(tr("CSV files MatterSense exports"));
    auto *form = new QFormLayout(group);
    auto *decimal = new QComboBox;
    decimal->addItem(tr("Point (1.5)"), QString("."));
    decimal->addItem(tr("Comma (1,5)"), QString(","));
    auto *columns = new QComboBox;
    columns->addItem(tr("Comma"), QString(","));
    columns->addItem(tr("Semicolon"), QString(";"));
    columns->addItem(tr("Tab"), QString("\t"));
    form->addRow(tr("Decimal mark"), decimal);
    form->addRow(tr("Between columns"), columns);
    auto *note = new QLabel(tr(
        "Spreadsheets set to Swedish, German, French and many other languages expect a comma "
        "for decimals and a semicolon between columns, and read a file written otherwise into "
        "one column. A comma for decimals needs a semicolon or a tab between columns.\n\n"
        "Used by File > Export curve as CSV. Records always keep a point for decimals and a "
        "comma between columns, as their specification says, so every program reads them "
        "alike. ms-analyze takes --csv-decimal and --csv-separator instead."));
    note->setWordWrap(true);
    form->addRow(note);
    v->addWidget(group);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    v->addWidget(buttons);

    // A comma for decimals cannot share the comma between columns: that
    // choice is greyed out, and taken off if it was the one chosen.
    auto follow = [decimal, columns] {
        const bool comma = decimal->currentData().toString() == ",";
        if (auto *m = qobject_cast<QStandardItemModel *>(columns->model()))
            m->item(0)->setEnabled(!comma);
        if (comma && columns->currentIndex() == 0)
            columns->setCurrentIndex(1);
    };
    decimal->setCurrentIndex(decimal->findData(QString(m_prefs.csv.decimal)));
    columns->setCurrentIndex(columns->findData(QString(m_prefs.csv.separator)));
    follow();
    connect(decimal, &QComboBox::currentIndexChanged, &dlg, follow);

    if (dlg.exec() != QDialog::Accepted)
        return;
    ms::core::Preferences p = m_prefs;
    p.csv = {columns->currentData().toString().at(0), decimal->currentData().toString().at(0)};
    if (const QString err = ms::core::savePreferences(p); !err.isEmpty()) {
        say(tr("The options were not saved: %1").arg(err), Tone::Problem);
        return;
    }
    m_prefs = p;
    m_prefsProblem.clear();
    say(tr("CSV exports: %1").arg(ms::core::csvFormatInWords(p.csv)), Tone::Done);
}

void MainWindow::exportPmd()
{
    const auto &a = m_session.analysis();
    if (!a)
        return;
    QString error;
    const QString ld = ms::core::pmdJsonLd(*a, m_session.specimen, &error);
    if (ld.isEmpty()) {
        say(tr("Nothing to export for Platform MaterialDigital: %1.").arg(error), Tone::Problem);
        return;
    }
    const QString base = m_session.specimen.id.isEmpty() ? QStringLiteral("test")
                                                         : m_session.specimen.id;
    QString path = chooseFile(true, tr("Export for Platform MaterialDigital"),
                              tr("JSON-LD (*.jsonld)"), base + ".jsonld");
    if (path.isEmpty())
        return;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(ld.toUtf8()) != ld.toUtf8().size()) {
        say(tr("The JSON-LD was not written: cannot write %1").arg(path), Tone::Problem);
        return;
    }
    say(tr("JSON-LD written to %1").arg(path), Tone::Done);
}

// A reported value typed, changed or cleared.
void MainWindow::readReported(int row)
{
    const QTableWidgetItem *i = m_results->item(row, ReportedColumn);
    const QString id = i->data(Qt::UserRole).toString(), text = i->text().trimmed();
    auto &values = m_session.reported.values;
    const auto at = std::find_if(values.begin(), values.end(), [&](const auto &v) { return v.result == id; });
    if (text.isEmpty()) {
        if (at != values.end())
            values.erase(at);
    } else {
        // What cannot be read is kept as typed, and the row says why.
        const auto v = ms::core::parseReported(id, text).value_or(ms::core::ReportedValue{id, text, {}});
        if (at != values.end())
            *at = v;
        else
            values.push_back(v);
    }
    // The table is made again: not while its own cell is still closing.
    QMetaObject::invokeMethod(this, [this] { refresh(); }, Qt::QueuedConnection);
}

void MainWindow::addReference()
{
    const QString path = chooseFile(false, tr("Add a reference curve"),
                                    tr("PlotTracer JSON export (*.json);;All files (*)"), {});
    if (path.isEmpty())
        return;
    QString error;
    const auto file = ms::core::readPlotTracer(path, &error);
    if (!file) {
        say(tr("%1 cannot be used: %2").arg(QFileInfo(path).fileName(), error), Tone::Problem);
        return;
    }
    // Which curve, which columns are strain and stress, in which units:
    // PlotTracer records labels but no units, so the user says; MatterSense's
    // guess from the labels is filled in.
    QDialog dlg(this);
    dlg.setObjectName(QStringLiteral("referenceDialog"));
    dlg.setWindowTitle(tr("Reference curve from %1").arg(QFileInfo(path).fileName()));
    auto *form = new QFormLayout(&dlg);
    auto *series = new QComboBox;
    auto *strainCol = new QComboBox, *stressCol = new QComboBox;
    auto *strainUnit = new QComboBox, *stressUnit = new QComboBox;
    // One graph's curves by name; with several graphs, each under its graph's.
    // The item holds which of the file's series it is.
    for (int i = 0; i < int(file->series.size()); ++i)
        if (const auto &s = file->series[i]; s.relation.isEmpty())
            series->addItem(s.shownName(), i);
    strainUnit->addItems(ms::core::referenceStrainUnits());
    stressUnit->addItems(ms::core::referenceStressUnits());
    form->addRow(tr("Curve"), series);
    form->addRow(tr("Strain column"), strainCol);
    form->addRow(tr("Strain unit"), strainUnit);
    form->addRow(tr("Stress column"), stressCol);
    form->addRow(tr("Stress unit"), stressUnit);
    auto fill = [&] {
        if (series->currentIndex() >= 0) {
            const auto &s = file->series[series->currentData().toInt()];
            for (QComboBox *c : {strainCol, stressCol}) {
                c->clear();
                c->addItems(s.columns);
            }
            const auto g = ms::core::guessReferenceColumns(s);
            if (!g.strainColumn.isEmpty())
                strainCol->setCurrentText(g.strainColumn);
            if (!g.stressColumn.isEmpty())
                stressCol->setCurrentText(g.stressColumn);
            if (!g.strainUnit.isEmpty())
                strainUnit->setCurrentText(g.strainUnit);
            if (!g.stressUnit.isEmpty())
                stressUnit->setCurrentText(g.stressUnit);
        }
    };
    fill();
    connect(series, &QComboBox::currentIndexChanged, &dlg, fill);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);
    if (series->count() == 0) {
        say(tr("%1 holds no curve, only error bars.").arg(QFileInfo(path).fileName()), Tone::Problem);
        return;
    }
    if (dlg.exec() != QDialog::Accepted)
        return;
    const auto &chosen = file->series[series->currentData().toInt()];
    error = m_session.addReferenceCurve(path, chosen.name, strainCol->currentText(),
                                        strainUnit->currentText(), stressCol->currentText(),
                                        stressUnit->currentText(), chosen.graph);
    if (!error.isEmpty()) {
        say(tr("The reference curve was not added: %1").arg(error), Tone::Problem);
        return;
    }
    refresh();
}

void MainWindow::chooseCompliance()
{
    const QString path = chooseFile(false, tr("Choose the machine's compliance table"),
                                    tr("Tables (*.csv *.txt *.tsv *.dat);;All files (*)"), {});
    if (path.isEmpty())
        return;
    const QString err = m_session.setCompliance(path);
    if (!err.isEmpty()) {
        say(tr("%1 cannot be used: %2").arg(QFileInfo(path).fileName(), err), Tone::Problem);
        return;
    }
    showSession();
    refresh();
}

void MainWindow::addUnlisted()
{
    const QString dir = m_session.recordDir();
    const QString err = ms::core::addUnlistedFiles(dir);
    if (err.isEmpty())
        m_session.openRecord(dir);
    showSession();
    refresh();
    if (!err.isEmpty()) {
        say(tr("The manifest was not changed: %1").arg(err), Tone::Problem);
    }
}

} // namespace ms::gui
