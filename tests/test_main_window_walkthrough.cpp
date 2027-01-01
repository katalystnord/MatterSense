// Walkthrough: the real main window, driven as a user would drive it.
//
// A walkthrough test may only do what something on screen tells it to do
// (CLAUDE.md). Before every action these cases read the banner at the top
// of the window, check it asks for exactly that, and then act on a control
// found by its visible label or text, never by an internal name. File
// dialogs are Qt's own here (MainWindow::setNativeDialogs(false)), filled
// in the way a user types a path.
//
// The Phase 2 exit criterion: open a CSV and produce a report using only
// on-screen guidance (ROADMAP). Phase 3 adds the same for a bending test,
// on a real testXpert export whose header holds the specimen's size.

#include "gui/Look.h"
#include "gui/MainWindow.h"
#include "core/Preferences.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QPushButton>
#include <QStandardItemModel>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMetaMethod>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPointer>
#include <QScopeGuard>
#include <QToolBar>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QScrollArea>
#include <QScrollBar>
#include <QRegularExpression>
#include <QSurfaceFormat>
#include <QTableWidget>
#include <QImage>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QVTKOpenGLNativeWidget.h>

#include <vtkRenderWindow.h>
#include <vtkPlot.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#ifdef Q_OS_LINUX
#include <unistd.h>
#endif
#include <vector>

#ifndef MS_FIXTURES
#error "MS_FIXTURES must point at tests/fixtures"
#endif

namespace {

QString fixture(const char *rel) { return QString(MS_FIXTURES) + "/" + rel; }

QString banner(QWidget *w)
{
    // The one next step, in the status bar; found by being the label that
    // starts with "Next:" or "Analysed", as the user sees it.
    for (QLabel *l : w->findChildren<QLabel *>())
        if (l->isVisible() && (l->text().startsWith("Next:") || l->text().startsWith("Analysed")))
            return l->text();
    return {};
}

// The row of the Test tree with that name, as the user reads it.
QTreeWidgetItem *treeItem(QWidget *w, const QString &name)
{
    for (QTreeWidget *t : w->findChildren<QTreeWidget *>())
        for (QTreeWidgetItemIterator it(t); *it; ++it)
            if ((*it)->text(0) == name)
                return *it;
    return nullptr;
}

// Clicks a row of the Test tree: its properties are then shown below it.
bool openItem(QWidget *w, const QString &name)
{
    QTreeWidgetItem *i = treeItem(w, name);
    if (!i)
        return false;
    QTreeWidget *t = i->treeWidget();
    t->scrollToItem(i);
    QTest::mouseClick(t->viewport(), Qt::LeftButton, {}, t->visualItemRect(i).center());
    return true;
}

// Whether the window says it: in a visible label, or in Messages.
bool said(QWidget *w, const QString &words)
{
    for (QLabel *l : w->findChildren<QLabel *>())
        if (l->isVisible() && l->text().contains(words))
            return true;
    for (QPlainTextEdit *e : w->findChildren<QPlainTextEdit *>())
        if (e->toPlainText().contains(words))
            return true;
    return false;
}

QDockWidget *dockTitled(QWidget *w, const QString &title)
{
    for (QDockWidget *d : w->findChildren<QDockWidget *>())
        if (d->windowTitle() == title)
            return d;
    return nullptr;
}

// The control a visible label names (QFormLayout sets the label's buddy).
template <class T>
T *labelled(QWidget *w, const QString &label)
{
    for (QLabel *l : w->findChildren<QLabel *>())
        if (l->isVisible() && l->text() == label && l->buddy())
            return qobject_cast<T *>(l->buddy());
    return nullptr;
}

QAction *menuItem(QMainWindow *w, const QString &menu, const QString &item)
{
    for (QAction *m : w->menuBar()->actions())
        if (m->text().remove('&') == menu && m->menu())
            for (QAction *a : m->menu()->actions())
                if (a->text().remove('&') == item)
                    return a;
    return nullptr;
}

QAbstractButton *button(QWidget *w, const QString &text)
{
    for (QAbstractButton *b : w->findChildren<QAbstractButton *>())
        if (b->isVisible() && b->text() == text)
            return b;
    return nullptr;
}

// Types a path into the file dialog that is about to open, and accepts it.
void answerFileDialog(const QString &path)
{
    auto attempt = std::make_shared<std::function<void(int)>>();
    *attempt = [path, attempt](int left) {
        auto *d = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
        if (!d) {
            if (left > 0)
                QTimer::singleShot(50, [attempt, left] { (*attempt)(left - 1); });
            return;
        }
        auto *name = d->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
        if (name) {
            name->setText(path);
            QTest::keyClick(name, Qt::Key_Return);
        } else {
            d->selectFile(path);
            QMetaObject::invokeMethod(d, "accept");
        }
    };
    QTimer::singleShot(0, [attempt] { (*attempt)(60); });
}

// Acts on the dialog titled `title` that is about to open, as a person
// would: `act` reads and sets its controls, and says whether to press OK
// (true) or Cancel (false). `seen` is set once the dialog was found.
void answerDialog(const QString &title, std::function<bool(QDialog *)> act, bool *seen)
{
    auto attempt = std::make_shared<std::function<void(int)>>();
    *attempt = [title, act, seen, attempt](int left) {
        auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!d || d->windowTitle() != title) {
            if (left > 0)
                QTimer::singleShot(50, [attempt, left] { (*attempt)(left - 1); });
            return;
        }
        *seen = true;
        const bool ok = act(d);
        auto *box = d->findChild<QDialogButtonBox *>();
        if (box && box->button(ok ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel))
            box->button(ok ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel)->click();
        else
            ok ? d->accept() : d->reject();
    };
    QTimer::singleShot(0, [attempt] { (*attempt)(60); });
}

// Chooses the item of a combo box whose text is `text`, as a click would.
bool chooseItem(QComboBox *c, const QString &text)
{
    const int i = c ? c->findText(text) : -1;
    if (i < 0)
        return false;
    c->setCurrentIndex(i);
    return true;
}

bool itemEnabled(QComboBox *c, const QString &text)
{
    auto *m = c ? qobject_cast<QStandardItemModel *>(c->model()) : nullptr;
    const int i = c ? c->findText(text) : -1;
    return m && i >= 0 && m->item(i)->isEnabled();
}

// With MS_WALKTHROUGH_SHOTS=<dir>, the window as the user sees it at each
// step is saved there (for a person to look at, and for the manual). It is
// never compared: a screenshot proves nothing a test can name.
void shot(QWidget *w, const char *name)
{
    const QString dir = qEnvironmentVariable("MS_WALKTHROUGH_SHOTS");
    if (dir.isEmpty())
        return;
    QDir().mkpath(dir);
    QTest::qWait(100);
    w->grab().save(dir + "/" + name + ".png");
}

void type(QLineEdit *e, const QString &text)
{
    e->clear();
    QTest::keyClicks(e, text);
}

QString cell(QTableWidget *t, const QString &result, int column)
{
    for (int r = 0; r < t->rowCount(); ++r)
        if (t->item(r, 0) && t->item(r, 0)->text() == result)
            return t->item(r, column) ? t->item(r, column)->text() : QString();
    return "no row " + result;
}

// The field to the right of a label, in a row of its own.
QLineEdit *labelledBeside(QWidget *w, const QString &label)
{
    for (QLabel *l : w->findChildren<QLabel *>())
        if (l->text() == label && l->isVisible())
            return l->parentWidget()->findChild<QLineEdit *>();
    return nullptr;
}

QTableWidget *resultsTable(QWidget *w)
{
    for (QTableWidget *t : w->findChildren<QTableWidget *>())
        if (t->isVisible() && t->horizontalHeaderItem(0)
            && t->horizontalHeaderItem(0)->text() == "Result")
            return t;
    return nullptr;
}

// The input panel's content fits its visible width: nothing is cut off at
// the right edge (it cannot be scrolled to sideways). A real export's long
// names and the bending rows once made it wider than the panel.
QString panelOverflow(QWidget *w)
{
    for (QScrollArea *a : w->findChildren<QScrollArea *>()) {
        if (!a->isVisible() || !a->widget())
            continue;
        const int need = a->widget()->minimumSizeHint().width();
        const int have = a->viewport()->width();
        if (need > have)
            return QString("the input panel needs %1 px and shows %2 px").arg(need).arg(have);
    }
    return {};
}

QByteArray bytesOf(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// The banner asks for the procedure first; picks the one whose name holds
// every one of `words`.
void chooseProcedure(QWidget *w, const QStringList &words)
{
    QVERIFY2(banner(w).contains("Choose the procedure"), qPrintable(banner(w)));
    auto *proc = labelled<QComboBox>(w, "Procedure");
    QVERIFY(proc);
    int found = -1;
    for (int i = 0; i < proc->count(); ++i) {
        bool all = true;
        for (const QString &word : words)
            all = all && proc->itemText(i).contains(word);
        if (all)
            found = i;
    }
    QVERIFY2(found >= 0, qPrintable("no procedure named " + words.join(", ") + " offered"));
    proc->setCurrentIndex(found);
}

// Follows the banner through ISO 6892-1 on the synthetic Ramberg-Osgood
// curve: a rectangular 15.708 mm x 5 mm specimen (S0 78.54 mm2, the
// fixture's), Le 50 mm.
void followToAnalysis(ms::gui::MainWindow &w)
{
    shot(&w, "1-start");
    chooseProcedure(&w, {"ISO 6892-1"});
    if (QTest::currentTestFailed())
        return;
    QVERIFY2(banner(&w).contains("File > Open data"), qPrintable(banner(&w)));
    QAbstractButton *open = button(&w, "Open data...");
    QVERIFY(open);
    answerFileDialog(fixture("synthetic/ro-continuous.csv"));
    QTest::mouseClick(open, Qt::LeftButton);

    // Columns and units come from the file; the banner moves on to the specimen.
    QVERIFY2(banner(&w).contains("width and thickness"), qPrintable(banner(&w)));
    shot(&w, "2-opened");
    auto *width = labelled<QLineEdit>(&w, "Width (mm)");
    auto *thickness = labelled<QLineEdit>(&w, "Thickness (mm)");
    QVERIFY(width && thickness);
    type(width, "15.708");
    QVERIFY2(banner(&w).contains("thickness"), qPrintable(banner(&w)));
    type(thickness, "5");

    QVERIFY2(banner(&w).contains("gauge length Le"), qPrintable(banner(&w)));
    auto *gauge = labelled<QLineEdit>(&w, "Gauge length Le (mm)");
    QVERIFY(gauge);
    type(gauge, "50");

    QVERIFY2(banner(&w).startsWith("Analysed"), qPrintable(banner(&w)));
    shot(&w, "3-analysed");
    QVERIFY2(panelOverflow(&w).isEmpty(), qPrintable(panelOverflow(&w)));
}

} // namespace

// No case reads or writes the real preferences file: each starts with
// none, in a folder of its own.
QString prefs()
{
    static QTemporaryDir config;
    return config.filePath("preferences.json");
}

class MainWindowWalkthrough : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        ms::gui::MainWindow::setNativeDialogs(false);
        ms::core::setPreferencesPathForTesting(prefs());
    }
    void init() { QFile::remove(prefs()); }

    // The CSV style is chosen once in File > Options and kept: a comma for
    // decimals moves the columns to semicolons and greys out the comma there,
    // the exported curve is written that way and the status bar says so, and
    // the next window opens with the same choice.
    void choose_the_csv_style_in_options_and_it_is_kept()
    {
        QTemporaryDir tmp;
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        followToAnalysis(w);
        if (QTest::currentTestFailed())
            return;
        QAction *options = menuItem(&w, "File", "Options...");
        QVERIFY2(options && options->isEnabled(), "no File > Options...");

        bool seen = false;
        QString said, columnsAfter;
        bool commaGreyed = false;
        answerDialog("Options", [&](QDialog *d) {
            for (QLabel *l : d->findChildren<QLabel *>())
                said += l->text() + "\n";
            QComboBox *dec = labelled<QComboBox>(d, "Decimal mark");
            QComboBox *sep = labelled<QComboBox>(d, "Between columns");
            if (!dec || !sep || sep->currentText() != "Comma")
                return false;
            chooseItem(dec, "Comma (1,5)");
            shot(d, "options-csv-style");
            columnsAfter = sep->currentText();
            commaGreyed = !itemEnabled(sep, "Comma");
            return true;
        }, &seen);
        options->trigger();
        QVERIFY2(seen, "File > Options... opened no dialog titled Options");
        QVERIFY2(said.contains("Swedish"), qPrintable(said));
        QVERIFY2(said.contains("Records"), qPrintable(said));
        QCOMPARE(columnsAfter, QStringLiteral("Semicolon"));
        QVERIFY2(commaGreyed, "a comma between columns is still offered with a decimal comma");

        answerFileDialog(tmp.path() + "/ro-curve.csv");
        menuItem(&w, "File", "Export curve as CSV...")->trigger();
        const QString table = QString::fromUtf8(bytesOf(tmp.path() + "/ro-curve.csv"));
        QVERIFY2(table.contains("\nstrain;stress_Pa;force_N;strain_percent;stress_MPa;t_source_s\n"),
                 qPrintable(table.left(900)));
        QVERIFY2(table.contains(";0,05\n"), qPrintable(table.left(900)));
        const QString status = w.statusBar()->currentMessage();
        QVERIFY2(status.contains("semicolon between columns, comma for decimals")
                     && status.contains("File > Options"),
                 qPrintable(status));

        // The next window: the same choice, read back from its own dialog.
        ms::gui::MainWindow next;
        bool seen2 = false;
        QString decimal2, columns2;
        answerDialog("Options", [&](QDialog *d) {
            decimal2 = labelled<QComboBox>(d, "Decimal mark")->currentText();
            columns2 = labelled<QComboBox>(d, "Between columns")->currentText();
            return false;
        }, &seen2);
        QVERIFY(menuItem(&next, "File", "Options..."));
        menuItem(&next, "File", "Options...")->trigger();
        QVERIFY(seen2);
        QCOMPARE(decimal2, QStringLiteral("Comma (1,5)"));
        QCOMPARE(columns2, QStringLiteral("Semicolon"));
    }

    // Cancel changes nothing: the curve keeps MatterSense's own style.
    void cancelling_options_changes_nothing()
    {
        QTemporaryDir tmp;
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        followToAnalysis(w);
        if (QTest::currentTestFailed())
            return;
        bool seen = false;
        answerDialog("Options", [&](QDialog *d) {
            chooseItem(labelled<QComboBox>(d, "Between columns"), "Tab");
            return false;
        }, &seen);
        QAction *options = menuItem(&w, "File", "Options...");
        QVERIFY2(options, "no File > Options...");
        options->trigger();
        QVERIFY(seen);
        QVERIFY(!QFile::exists(prefs()));
        answerFileDialog(tmp.path() + "/c.csv");
        menuItem(&w, "File", "Export curve as CSV...")->trigger();
        QVERIFY(bytesOf(tmp.path() + "/c.csv").contains("\nstrain,stress_Pa,"));
    }

    // A preferences file MatterSense cannot use is said on screen, never used
    // in silence.
    void a_damaged_preferences_file_is_said_on_screen()
    {
        QFile f(prefs());
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{ not json");
        f.close();
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        bool said = false;
        for (QLabel *l : w.findChildren<QLabel *>())
            said = said || (l->isVisible() && l->text().contains("preferences")
                            && l->text().contains("not used"));
        QVERIFY2(said, "a damaged preferences file is not mentioned on screen");
    }

    void the_window_names_the_application_and_what_it_is()
    {
        ms::gui::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY2(window.windowTitle().contains(QStringLiteral("MatterSense")),
                 qPrintable(window.windowTitle()));
        QVERIFY2(window.windowTitle().contains(
                     QStringLiteral("from testing to material card")),
                 qPrintable(window.windowTitle()));
    }

    void the_first_screen_asks_for_the_procedure_and_says_where_results_will_appear()
    {
        ms::gui::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY2(banner(&window).contains("Choose the procedure"), qPrintable(banner(&window)));
        QVERIFY2(banner(&window).contains("bending"), qPrintable(banner(&window)));
        QVERIFY(button(&window, "Open data..."));
        bool says = false;
        for (QLabel *l : window.findChildren<QLabel *>())
            says = says || (l->isVisible() && l->text().contains("No analysis yet"));
        QVERIFY(says);
        QVERIFY(!menuItem(&window, "File", "Export report...")->isEnabled());
    }

    // The layout GridForge has (David, 2026-12-30): one tree at the left with
    // the chosen row's properties under it, the chart in the middle, results
    // and messages below, every toolbar button with a picture and a tip.
    void the_window_is_laid_out_as_its_family_is()
    {
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        for (const char *row : {"Procedure", "Data", "Specimen", "Notes on the curve", "Results"})
            QVERIFY2(treeItem(&w, row), row);
        QDockWidget *test = dockTitled(&w, "Test"), *properties = dockTitled(&w, "Properties"),
                    *results = dockTitled(&w, "Results"), *messages = dockTitled(&w, "Messages");
        QVERIFY(test && properties && results && messages);
        QVERIFY(w.dockWidgetArea(test) == Qt::LeftDockWidgetArea);
        QVERIFY(properties->mapTo(&w, QPoint()).y() > test->mapTo(&w, QPoint()).y());
        QVERIFY(w.dockWidgetArea(results) == Qt::BottomDockWidgetArea);
        // The chart has most of the window, not what is left over.
        QVERIFY2(w.chartWidget()->height() * 2 > w.height(),
                 qPrintable(QString::number(w.chartWidget()->height())));

        int buttons = 0;
        for (QToolBar *bar : w.findChildren<QToolBar *>())
            for (QAction *a : bar->actions()) {
                if (a->isSeparator())
                    continue;
                ++buttons;
                // Its pixels: a QIcon that can draw nothing is not null.
                const QImage i = a->icon().pixmap(24, 24).toImage();
                bool drawn = false;
                for (int y = 0; y < i.height(); ++y)
                    for (int x = 0; x < i.width(); ++x)
                        drawn = drawn || qAlpha(i.pixel(x, y)) > 0;
                QVERIFY2(drawn, qPrintable(a->text() + " has no picture"));
                QVERIFY2(!a->toolTip().isEmpty(), qPrintable(a->text()));
            }
        QVERIFY2(buttons >= 7, qPrintable(QString::number(buttons)));
        // The next step is in the status bar, whole when pointed at.
        bool inBar = false;
        for (QLabel *l : w.statusBar()->findChildren<QLabel *>())
            inBar = inBar || (l->isVisible() && l->text().startsWith("Next:") && l->toolTip() == l->text());
        QVERIFY(inBar);
    }

    // The tree is the checklist: what is missing says why, and what is done
    // says what was given.
    void the_tree_says_what_is_done_and_what_is_missing()
    {
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QVERIFY(treeItem(&w, "Procedure")->toolTip(0).startsWith("Missing: Choose the procedure"));
        followToAnalysis(w);
        if (QTest::currentTestFailed())
            return;
        QVERIFY2(treeItem(&w, "Procedure")->text(1).contains("ISO 6892-1"),
                 qPrintable(treeItem(&w, "Procedure")->text(1)));
        QVERIFY2(treeItem(&w, "Data")->text(1).contains("ro-continuous.csv"),
                 qPrintable(treeItem(&w, "Data")->text(1)));
        for (const char *row : {"Procedure", "Data", "Specimen"})
            QVERIFY2(treeItem(&w, row)->toolTip(0).startsWith("Done"),
                     qPrintable(treeItem(&w, row)->toolTip(0)));
        // Each result is a row, with its value.
        QVERIFY(treeItem(&w, "Rp0.2"));
        QCOMPARE(treeItem(&w, "Rp0.2")->text(1), QStringLiteral("300 MPa"));
        QVERIFY(openItem(&w, "ReH"));
        QVERIFY2(said(&w, "no yield point"), "why ReH is missing is not in Properties");

        // Taking the thickness away again: Specimen is what is missing.
        QVERIFY(openItem(&w, "Specimen"));
        labelled<QLineEdit>(&w, "Thickness (mm)")->clear();
        QVERIFY2(treeItem(&w, "Specimen")->toolTip(0).startsWith("Missing: "),
                 qPrintable(treeItem(&w, "Specimen")->toolTip(0)));
        QVERIFY(!treeItem(&w, "Rp0.2"));
    }

    // Properties go where the next step is, but never leave a page someone
    // chose to work on while the step stays the same.
    void properties_follow_the_next_step_and_leave_a_chosen_page_alone()
    {
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        chooseProcedure(&w, {"ISO 6892-1"});
        if (QTest::currentTestFailed())
            return;
        QVERIFY2(labelled<QComboBox>(&w, "Force column"), "Data is next, and its page is not shown");
        answerFileDialog(fixture("synthetic/ro-continuous.csv"));
        QTest::mouseClick(button(&w, "Open data..."), Qt::LeftButton);
        QVERIFY2(labelled<QLineEdit>(&w, "Width (mm)"), "Specimen is next, and its page is not shown");
        QVERIFY(openItem(&w, "Data"));
        auto *time = labelled<QComboBox>(&w, "Time column");
        QVERIFY(time);
        time->setCurrentIndex(0);
        auto *force = labelled<QComboBox>(&w, "Force unit");
        QVERIFY(force);
        force->setCurrentIndex(force->findText("N"));
        QVERIFY2(labelled<QComboBox>(&w, "Force unit"), "the page was taken away while it was used");
    }

    // Zoomed with the wheel, the whole curve comes back with one button.
    void the_whole_curve_comes_back_after_a_zoom()
    {
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        followToAnalysis(w);
        if (QTest::currentTestFailed())
            return;
        auto span = [&] { return std::fabs(w.chart()->dataX(700) - w.chart()->dataX(200)); };
        w.chartWidget()->renderWindow()->Render();
        const double whole = span();
        QAction *zoom = menuItem(&w, "View", "Zoom to the modulus window");
        QAction *all = menuItem(&w, "View", "Show the whole curve");
        QVERIFY(zoom && all && zoom->isEnabled() && all->isEnabled());
        zoom->trigger();
        QVERIFY2(span() < whole / 5, qPrintable(QString("%1 of %2").arg(span()).arg(whole)));
        // Moving the window's edge there redraws the chart and stays there.
        const double close = span();
        type(labelled<QLineEdit>(&w, "From (%)"), "0.02");
        type(labelled<QLineEdit>(&w, "To (%)"), "0.1");
        QTest::keyClick(labelled<QLineEdit>(&w, "To (%)"), Qt::Key_Return);
        QVERIFY2(std::fabs(span() - close) < 1e-6 * close, "the zoom was lost when the window moved");
        all->trigger();
        QVERIFY2(std::fabs(span() - whole) < 1e-6 * whole,
                 qPrintable(QString("%1 of %2").arg(span()).arg(whole)));
    }

    // What was written, and where, is said and stays said.
    void a_written_file_is_named_in_messages()
    {
        QTemporaryDir tmp;
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        followToAnalysis(w);
        if (QTest::currentTestFailed())
            return;
        const QString svg = tmp.path() + "/named.svg";
        answerFileDialog(svg);
        menuItem(&w, "File", "Export chart...")->trigger();
        bool named = false;
        for (QPlainTextEdit *e : w.findChildren<QPlainTextEdit *>())
            named = named || e->toPlainText().contains(svg);
        QVERIFY(named);
    }

    void the_chart_area_renders_vtk_inside_qt()
    {
        ms::gui::MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVTKOpenGLNativeWidget *chart = window.chartWidget();
        QVERIFY(chart);
        QVERIFY(chart->isVisible());
        vtkRenderWindow *renderWindow = chart->renderWindow();
        QVERIFY(renderWindow);
        renderWindow->Render();
        // A render window that never got a GL context reports a zero size;
        // one that rendered reports the widget's.
        const int *size = renderWindow->GetSize();
        QVERIFY2(size[0] > 0 && size[1] > 0,
                 qPrintable(QStringLiteral("%1 x %2").arg(size[0]).arg(size[1])));
    }

    // The Phase 2 exit criterion.
    void open_a_csv_and_export_a_report_following_the_screen()
    {
        QTemporaryDir tmp;
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        followToAnalysis(w);
        if (QTest::currentTestFailed())
            return;

        QTableWidget *t = resultsTable(&w);
        QVERIFY(t);
        QCOMPARE(cell(t, "Rp0.2", 1), QStringLiteral("300"));
        QCOMPARE(cell(t, "Rm", 1), QStringLiteral("500"));
        bool aligned = false;
        for (QLabel *l : w.findChildren<QLabel *>())
            aligned = aligned || (l->isVisible() && l->text().contains("not to the standard"));
        QVERIFY2(aligned, "the window does not say the results are not to the standard");

        // The banner says where the report is: File > Export report.
        QVERIFY(banner(&w).contains("File > Export report"));
        QAction *report = menuItem(&w, "File", "Export report...");
        QVERIFY(report && report->isEnabled());
        const QString pdf = tmp.path() + "/RO-1.pdf";
        answerFileDialog(pdf);
        report->trigger();
        QVERIFY2(bytesOf(pdf).startsWith("%PDF"), "no PDF written");
        if (!qEnvironmentVariable("MS_WALKTHROUGH_SHOTS").isEmpty())
            QFile::copy(pdf, qEnvironmentVariable("MS_WALKTHROUGH_SHOTS") + "/report.pdf");

        const QString html = tmp.path() + "/RO-1.html";
        answerFileDialog(html);
        report->trigger();
        const QString page = QString::fromUtf8(bytesOf(html));
        QVERIFY(page.contains("<td>300</td>"));
        QVERIFY(page.contains("not to the standard"));
        QVERIFY2(page.contains("data:image/svg+xml;base64,"), "the chart is not in the report as SVG");
    }

    void a_saved_record_opens_again_with_the_same_results_and_nothing_to_report()
    {
        QTemporaryDir tmp;
        const QString dir = tmp.path() + "/RO-1";
        {
            ms::gui::MainWindow w;
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            followToAnalysis(w);
            if (QTest::currentTestFailed())
                return;
            QAction *save = menuItem(&w, "File", "Save record...");
            QVERIFY(save && save->isEnabled());
            answerFileDialog(dir);
            save->trigger();
            QVERIFY(QFile::exists(dir + "/manifest.msrec"));
        }
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        answerFileDialog(dir + "/manifest.msrec");
        menuItem(&w, "File", "Open record...")->trigger();
        QVERIFY2(banner(&w).startsWith("Analysed"), qPrintable(banner(&w)));
        QCOMPARE(cell(resultsTable(&w), "Rp0.2", 1), QStringLiteral("300"));
        QVERIFY(openItem(&w, "Specimen"));
        QCOMPARE(labelled<QLineEdit>(&w, "Width (mm)")->text(), QStringLiteral("15.708"));
        QVERIFY(!button(&w, "Add them to the record's manifest"));
    }

    void a_file_another_tool_left_in_a_record_is_offered_not_adopted()
    {
        QTemporaryDir tmp;
        const QString dir = tmp.path() + "/RO-1";
        {
            ms::gui::MainWindow w;
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            followToAnalysis(w);
            if (QTest::currentTestFailed())
                return;
            answerFileDialog(dir);
            menuItem(&w, "File", "Save record...")->trigger();
        }
        QDir().mkpath(dir + "/analyses/fit");
        QFile f(dir + "/analyses/fit/fit.py");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("print(1)\n");
        f.close();

        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        answerFileDialog(dir + "/manifest.msrec");
        menuItem(&w, "File", "Open record...")->trigger();
        bool said = false;
        for (QLabel *l : w.findChildren<QLabel *>())
            said = said || (l->isVisible() && l->text().contains("analyses/fit/fit.py"));
        QVERIFY2(said, "the unlisted file is not named on screen");
        QAbstractButton *add = button(&w, "Add them to the record's manifest");
        QVERIFY(add);
        QTest::mouseClick(add, Qt::LeftButton);
        QVERIFY(bytesOf(dir + "/manifest.msrec").contains("analyses/fit/fit.py"));
        QVERIFY(!button(&w, "Add them to the record's manifest"));
    }

    // macOS 26's own text is wider, and the panel cut it off (2026-12-31).
    void the_input_panel_is_as_wide_as_its_text_needs()
    {
        const QFont usual = QApplication::font();
        QFont wide = usual;
        wide.setPointSizeF(usual.pointSizeF() * 1.3);
        QApplication::setFont(wide);
        const auto back = qScopeGuard([&] { QApplication::setFont(usual); });
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        followToAnalysis(w);  // looks at the panel's width on the way
        QVERIFY2(panelOverflow(&w).isEmpty(), qPrintable(panelOverflow(&w)));
    }

    // One width, enough for the widest page: a panel that widens as a page
    // is shown moves the chart under the user's hand, and cuts the page off
    // until it has (seen on macOS 26, 2026-12-31).
    void the_input_panel_keeps_its_width_from_page_to_page()
    {
        const QFont usual = QApplication::font();
        const auto back = qScopeGuard([&] { QApplication::setFont(usual); });
        for (const double larger : {1.0, 1.15, 1.3}) {
            QFont font = usual;
            font.setPointSizeF(usual.pointSizeF() * larger);
            QApplication::setFont(font);
            ms::gui::MainWindow w;
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            auto *panel = w.findChild<QScrollArea *>("properties");
            auto *tree = w.findChild<QTreeWidget *>();
            QVERIFY(panel && tree);
            const int width = panel->width();
            for (int i = 0; i < tree->topLevelItemCount(); ++i) {
                QTreeWidgetItem *row = tree->topLevelItem(i);
                QTest::mouseClick(tree->viewport(), Qt::LeftButton, {},
                                  tree->visualItemRect(row).center());
                // At once, and when all is settled.
                for (int settled = 0; settled < 2; ++settled) {
                    const QString what = QString("%1, text %2 times: %3 px, was %4 px; %5")
                                             .arg(row->text(0)).arg(larger).arg(panel->width())
                                             .arg(width).arg(panelOverflow(&w));
                    QVERIFY2(panel->width() == width && panelOverflow(&w).isEmpty(),
                             qPrintable(what));
                    QTest::qWait(50);
                }
            }
        }
    }

    // Windows and macOS found it (2026-12-31): with larger text in a window
    // of 1000 px the card was wider than its place and cut off at the right.
    void the_card_fits_a_narrow_window_with_large_text()
    {
        const QFont usual = QApplication::font();
        const auto back = qScopeGuard([&] { QApplication::setFont(usual); });
        for (const double larger : {1.0, 1.3, 1.6}) {
            QFont font = usual;
            font.setPointSizeF(usual.pointSizeF() * larger);
            QApplication::setFont(font);
            ms::gui::MainWindow w;
            w.resize(1000, 700);
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            QVERIFY(openItem(&w, "Material card"));
            QTest::qWait(50);
            shot(&w, "card-narrow");
            QVERIFY2(panelOverflow(&w).isEmpty(),
                     qPrintable(QString("text %1 times: %2").arg(larger).arg(panelOverflow(&w))));
            // Not at the cost of a window too wide for a small laptop.
            if (larger < 1.5)
                QVERIFY2(w.width() <= 1280, qPrintable(QString("text %1 times: %2 px wide").arg(larger).arg(w.width())));
        }
    }

    // Windows and macOS found it (2026-12-31): the field being typed in
    // reports its value as it loses focus, here to a window half gone.
    void the_window_goes_away_while_a_field_is_being_typed_in()
    {
        QPointer<QLineEdit> typed;
        int reported = 0;
        {
            ms::gui::MainWindow w;
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            followToAnalysis(w);
            if (QTest::currentTestFailed())
                return;
            w.activateWindow();
            QVERIFY(QTest::qWaitForWindowActive(&w));
            for (QLineEdit *e : w.findChildren<QLineEdit *>())
                if (e->isVisible() && e->isEnabled() && !e->isReadOnly())
                    typed = e;
            QVERIFY(typed);
            typed->setFocus();
            QVERIFY(typed->hasFocus());
            QTest::keyClicks(typed, "1");
            connect(typed, &QLineEdit::editingFinished, qApp, [&reported] { ++reported; });
        }
        QVERIFY2(reported > 0, "the field did not report as the window went: nothing was tried");
    }

    void a_file_that_is_not_a_table_is_refused_on_screen_without_a_dialog()
    {
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        answerFileDialog(fixture("profiles/user-polymer.json"));
        QTest::mouseClick(button(&w, "Open data..."), Qt::LeftButton);
        bool said = false;
        for (QLabel *l : w.findChildren<QLabel *>())
            said = said || (l->isVisible() && l->text().contains("could not be opened"));
        QVERIFY(said);
        QVERIFY(!QApplication::activeModalWidget());
        // Nothing was taken in: the banner still asks for the first step.
        QVERIFY2(banner(&w).contains("Choose the procedure"), qPrintable(banner(&w)));
    }

    // The Phase 3 walkthrough: a real four-point bending export from
    // testXpert III (TU Braunschweig, CC BY 4.0), followed by the banner
    // to testXpert's own modulus, and a report.
    void bend_a_real_beam_and_export_a_report_following_the_screen()
    {
        QTemporaryDir tmp;
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        chooseProcedure(&w, {"ISO 14125", "four-point"});
        if (QTest::currentTestFailed())
            return;
        // A bend specimen is a rectangular beam: no shape to choose.
        QVERIFY(openItem(&w, "Specimen"));
        QVERIFY(!labelled<QComboBox>(&w, "Shape"));
        QVERIFY(labelled<QLineEdit>(&w, "Support span L (mm)"));
        QVERIFY(!labelled<QLineEdit>(&w, "Gauge length Le (mm)"));

        QVERIFY2(banner(&w).contains("File > Open data"), qPrintable(banner(&w)));
        answerFileDialog(fixture(
            "braunschweig-14125/4PB_DIN14125_NFK_Osten_19122024_Hemp80_Cdry_reference_class3_1.CSV"));
        QTest::mouseClick(button(&w, "Open data..."), Qt::LeftButton);

        // testXpert writes no units; the banner asks for each.
        QVERIFY2(banner(&w).contains("unit of the force column"), qPrintable(banner(&w)));
        auto *forceUnit = labelled<QComboBox>(&w, "Force unit");
        QVERIFY(forceUnit);
        forceUnit->setCurrentIndex(forceUnit->findText("N"));
        QVERIFY2(banner(&w).contains("unit of the deflection column"), qPrintable(banner(&w)));
        auto *defUnit = labelled<QComboBox>(&w, "Deflection unit");
        QVERIFY2(defUnit, "the displacement is not called the deflection in a bend test");
        defUnit->setCurrentIndex(defUnit->findText("mm"));

        // Width, thickness and span come from the file's header, and say so.
        QCOMPARE(labelled<QLineEdit>(&w, "Width (mm)")->text(), QStringLiteral("14.85"));
        QCOMPARE(labelled<QLineEdit>(&w, "Thickness (mm)")->text(), QStringLiteral("2.52"));
        QCOMPARE(labelled<QLineEdit>(&w, "Support span L (mm)")->text(), QStringLiteral("45"));

        QVERIFY2(banner(&w).contains("loading span"), qPrintable(banner(&w)));
        type(labelled<QLineEdit>(&w, "Loading span (mm)"), "15");
        QVERIFY2(banner(&w).contains("where the deflection was measured"), qPrintable(banner(&w)));
        shot(&w, "bend-1-where");
        auto *at = labelled<QComboBox>(&w, "Deflection measured at");
        QVERIFY(at);
        at->setCurrentIndex(at->findText("Loading points (crosshead)"));

        QVERIFY2(banner(&w).startsWith("Analysed"), qPrintable(banner(&w)));
        shot(&w, "bend-2-analysed");
        w.resize(1400, 950);
        shot(&w, "site-composite");
        QVERIFY2(panelOverflow(&w).isEmpty(), qPrintable(panelOverflow(&w)));
        QTableWidget *t = resultsTable(&w);
        QVERIFY(t);
        // testXpert III printed 8.54 GPa and 174.162 MPa for this specimen.
        QCOMPARE(cell(t, "Ef", 1), QStringLiteral("8.54"));
        QCOMPARE(cell(t, "sigma_fM", 1), QStringLiteral("174.2"));

        const QString html = tmp.path() + "/Ref_32.html";
        answerFileDialog(html);
        menuItem(&w, "File", "Export report...")->trigger();
        const QString page = QString::fromUtf8(bytesOf(html));
        QVERIFY(page.contains("Flexural test report"));
        QVERIFY(page.contains("Support span L"));
        QVERIFY(page.contains("the loading points"));
        QVERIFY(page.contains("<td>8.54</td>"));
        QVERIFY2(page.contains("loading-span-to-span"), "the fixture check is not in the report");
    }

    // One real test of each kind, by what the screen asks for. The pictures
    // of the website's first screen come from here (site-*.png).
    void a_steel_pulled_and_a_foam_pressed_are_analysed_on_screen()
    {
        {
            // BAM's S355, specimen Zx2, S0 as BAM measured it; BAM's own
            // evaluation: ReH 379 MPa, Rm 504 MPa.
            ms::gui::MainWindow w;
            w.resize(1400, 950);
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            chooseProcedure(&w, {"ISO 6892-1"});
            if (QTest::currentTestFailed())
                return;
            answerFileDialog(fixture("bam-s355/Zx2.csv"));
            QTest::mouseClick(button(&w, "Open data..."), Qt::LeftButton);
            QVERIFY2(banner(&w).contains("width and thickness"), qPrintable(banner(&w)));
            QVERIFY(chooseItem(labelled<QComboBox>(&w, "Shape"), "Cross-section area given"));
            type(labelled<QLineEdit>(&w, "Cross-section S0 (mm2)"), "120.443771");
            type(labelled<QLineEdit>(&w, "Specimen id"), "Zx2");
            type(labelled<QLineEdit>(&w, "Material"), "S355 steel");
            QVERIFY2(banner(&w).startsWith("Analysed"), qPrintable(banner(&w)));
            QCOMPARE(cell(resultsTable(&w), "ReH", 1), QStringLiteral("379"));
            QCOMPARE(cell(resultsTable(&w), "Rm", 1), QStringLiteral("504"));
            QCOMPARE(treeItem(&w, "Specimen")->text(1), QStringLiteral("Zx2, S355 steel"));
            // The extensometer came off before the maximum, so Rm has no place
            // on the curve, and the legend does not promise one.
            QStringList plots;
            for (vtkIdType i = 0; i < w.chart()->GetNumberOfPlots(); ++i)
                plots << QString::fromStdString(w.chart()->GetPlot(i)->GetLabel());
            QVERIFY2(plots.contains("ReH") && !plots.contains("Rm"), qPrintable(plots.join(", ")));
            shot(&w, "site-steel");
        }
        {
            // A foam cube (Pires da Silva 2023), its sizes from the
            // archive's list; there is no published result to compare with.
            ms::gui::MainWindow w;
            w.resize(1400, 950);
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            chooseProcedure(&w, {"ISO 844"});
            if (QTest::currentTestFailed())
                return;
            answerFileDialog(fixture("puf-d1621/1BAT-DIR1-1.TRA"));
            QTest::mouseClick(button(&w, "Open data..."), Qt::LeftButton);
            type(labelled<QLineEdit>(&w, "Material"), "Polyurethane foam");
            type(labelled<QLineEdit>(&w, "Width (mm)"), "50.4");
            type(labelled<QLineEdit>(&w, "Thickness (mm)"), "50.8");
            QVERIFY2(banner(&w).contains("L0"), qPrintable(banner(&w)));
            type(labelled<QLineEdit>(&w, "Height or gauge L0 (mm)"), "50");
            QVERIFY2(banner(&w).startsWith("Analysed"), qPrintable(banner(&w)));
            QVERIFY2(treeItem(&w, "sigma_m")->text(1).endsWith("kPa"),
                     qPrintable(treeItem(&w, "sigma_m")->text(1)));
            // Two strengths close together are both readable.
            const auto &boxes = w.chart()->labelBoxes();
            QCOMPARE(boxes.size(), std::size_t(2));
            QVERIFY(boxes[0].w > 20 && boxes[0].h > 5);
            QVERIFY2(!boxes[0].overlaps(boxes[1]), "one result's label covers another's");
            QVERIFY2(panelOverflow(&w).isEmpty(), qPrintable(panelOverflow(&w)));
            // Everything asked for is in view, so there is nothing to scroll.
            auto *props = w.findChild<QScrollArea *>("properties");
            QVERIFY(props);
            QTest::qWait(100);  // the panel settles after the last field
            QCOMPARE(props->verticalScrollBar()->maximum(), 0);
            shot(&w, "site-foam");
        }
    }

    // Annotated figures: the regions the analysis found, labels at the
    // results, the user's own notes, a modulus window moved by typing and
    // by dragging, and the chart exported as SVG, PDF and PNG with all of
    // it; the PDF report's chart is vector.
    void annotate_the_curve_move_the_modulus_window_and_export_the_figure()
    {
        QTemporaryDir tmp;
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        followToAnalysis(w);
        if (QTest::currentTestFailed())
            return;

        // The regions are in the chart, each with its legend label.
        QStringList plots;
        for (vtkIdType i = 0; i < w.chart()->GetNumberOfPlots(); ++i)
            plots << QString::fromStdString(w.chart()->GetPlot(i)->GetLabel());
        for (const char *r : {"Modulus fit (E)", "Uniform elongation", "Necking"})
            QVERIFY2(plots.contains(r), qPrintable(plots.join(", ")));
        QTableWidget *t = resultsTable(&w);
        QVERIFY(t);
        const QString procedureE = cell(t, "E", 1);

        // Type a window, as the hint under the chart says.
        auto *from = labelled<QLineEdit>(&w, "From (%)");
        auto *to = labelled<QLineEdit>(&w, "To (%)");
        QVERIFY(from && to);
        type(from, "0.2");
        type(to, "2");
        QTest::keyClick(to, Qt::Key_Return);
        QVERIFY2(cell(t, "E", 1) != procedureE, qPrintable(cell(t, "E", 1)));
        bool said = false;
        for (QLabel *l : w.findChildren<QLabel *>())
            said = said || (l->isVisible() && l->text().contains("chosen by the user"));
        QVERIFY2(said, "the window does not say the modulus window was the user's");
        const QString typedE = cell(t, "E", 1);

        // Drag the window's end edge on the chart from 2 % to 6 %.
        QVTKOpenGLNativeWidget *chart = w.chartWidget();
        const double dpr = chart->devicePixelRatioF();
        const int hPx = chart->renderWindow()->GetSize()[1];
        auto widgetPoint = [&](double strainPct) {
            const float sx = w.chart()->sceneX(strainPct);
            const float sy = w.chart()->sceneY(250.0);
            return QPoint(int(sx / dpr + 0.5), int((hPx - sy) / dpr + 0.5));
        };
        const QPoint grab = widgetPoint(2.0), drop = widgetPoint(6.0);
        QTest::mousePress(chart, Qt::LeftButton, {}, grab);
        QMouseEvent move(QEvent::MouseMove, QPointF(drop), chart->mapToGlobal(QPointF(drop)),
                         Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(chart, &move);
        QTest::mouseRelease(chart, Qt::LeftButton, {}, drop);
        bool ok = false;
        const double dragged = to->text().toDouble(&ok);
        QVERIFY2(ok && std::fabs(dragged - 6.0) < 0.5,
                 qPrintable("To (%) after the drag: " + to->text()));
        QCOMPARE(from->text(), QStringLiteral("0.2"));
        QVERIFY2(cell(t, "E", 1) != typedE, "dragging the edge did not refit the modulus");

        // Back to the procedure's own window.
        QAbstractButton *reset = button(&w, "Use the procedure's window");
        QVERIFY(reset && reset->isEnabled());
        QTest::mouseClick(reset, Qt::LeftButton);
        QCOMPARE(cell(t, "E", 1), procedureE);

        // Notes on the curve: one at a strain, one over a span.
        QVERIFY(openItem(&w, "Notes on the curve"));
        QTest::mouseClick(button(&w, "Add note"), Qt::LeftButton);
        QTableWidget *notes = nullptr;
        for (QTableWidget *nt : w.findChildren<QTableWidget *>())
            if (nt->isVisible() && nt->horizontalHeaderItem(0)
                && nt->horizontalHeaderItem(0)->text() == "At strain (%)")
                notes = nt;
        QVERIFY(notes);
        QCOMPARE(notes->rowCount(), 1);
        notes->item(0, 0)->setText("0.35");
        notes->item(0, 2)->setText("first slip");
        QTest::mouseClick(button(&w, "Add span"), Qt::LeftButton);
        QCOMPARE(notes->rowCount(), 2);
        notes->item(1, 0)->setText("34");
        notes->item(1, 1)->setText("41");
        notes->item(1, 2)->setText("necking, by eye");
        shot(&w, "4-annotated");

        // Export the chart in all three forms.
        QAction *exportChart = menuItem(&w, "File", "Export chart...");
        QVERIFY(exportChart && exportChart->isEnabled());
        const QString svg = tmp.path() + "/fig.svg";
        answerFileDialog(svg);
        exportChart->trigger();
        const QString page = QString::fromUtf8(bytesOf(svg));
        QVERIFY2(page.contains("<svg"), "no SVG written");
        for (const char *text : {"Rp0.2 = 300 MPa", "Rm = 500 MPa", "first slip",
                                 "necking, by eye", "Uniform elongation", "Modulus fit (E)"})
            QVERIFY2(page.contains(QString::fromUtf8(text)), text);
        // Readable as SVG means as browsers and Inkscape read it: no element
        // both scaled and clipped (VTK's exporter wrote that, and the curve
        // vanished outside Qt).
        QVERIFY2(!QRegularExpression(R"(<g [^>]*transform="[^"]*"[^>]*clip-path=)").match(page).hasMatch()
                     && !QRegularExpression(R"(<g [^>]*clip-path="[^"]*"[^>]*transform=)").match(page).hasMatch(),
                 "a group is both transformed and clipped: the curve is clipped away");
        QVERIFY2(page.contains("<polyline"), "the curve is not in the SVG");
        // What VTK writes that other renderers misread is rewritten: markers
        // as circles (Qt's SVG renderer skips <use> of a symbol), text
        // anchors SVG has, and no baseline attribute Qt ignores.
        QVERIFY2(!page.contains("#Circle\""), "markers are still <use> of a symbol");
        QVERIFY2(!page.contains("text-anchor=\"right\""), "text-anchor right is not SVG");
        QVERIFY2(!page.contains("alignment-baseline"), "alignment-baseline left in");
        if (!qEnvironmentVariable("MS_WALKTHROUGH_SHOTS").isEmpty())
            QFile::copy(svg, qEnvironmentVariable("MS_WALKTHROUGH_SHOTS") + "/figure.svg");

        const QString pdf = tmp.path() + "/fig.pdf";
        answerFileDialog(pdf);
        exportChart->trigger();
        QVERIFY2(bytesOf(pdf).startsWith("%PDF"), "no PDF written");
        QVERIFY2(!bytesOf(pdf).contains("/Subtype /Image"), "the PDF chart is a picture, not vectors");

        const QString png = tmp.path() + "/fig.png";
        answerFileDialog(png);
        exportChart->trigger();
        const QImage img(png);
        QVERIFY2(!img.isNull(), "no PNG written");
        QCOMPARE(img.width(), 2400);

        // The PDF report's chart is drawn from the same SVG: no raster in it.
        const QString report = tmp.path() + "/report.pdf";
        answerFileDialog(report);
        menuItem(&w, "File", "Export report...")->trigger();
        QVERIFY2(bytesOf(report).startsWith("%PDF"), "no report written");
        QVERIFY2(!bytesOf(report).contains("/Subtype /Image"), "the report's chart is a picture");
        if (!qEnvironmentVariable("MS_WALKTHROUGH_SHOTS").isEmpty())
            QFile::copy(report, qEnvironmentVariable("MS_WALKTHROUGH_SHOTS") + "/report-annotated.pdf");
    }

    // Phase 4: the material card, yield points and CalculiX block, the
    // curve as VTK and as CSV (2026-12-16), from the File menu; bending is
    // refused on screen.
    void export_for_freecad_calculix_vtk_and_csv_from_the_menu()
    {
        QTemporaryDir tmp;
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        followToAnalysis(w);
        if (QTest::currentTestFailed())
            return;
        QAction *fc = menuItem(&w, "Card", "Save material card...");
        QVERIFY(fc && fc->isEnabled());
        answerFileDialog(tmp.path() + "/steel.FCMat");
        fc->trigger();
        const QString card = QString::fromUtf8(bytesOf(tmp.path() + "/steel.FCMat"));
        QVERIFY2(card.contains("UltimateTensileStrength: \"500 MPa\""), qPrintable(card.left(400)));
        const QString yp = QString::fromUtf8(bytesOf(tmp.path() + "/steel-yieldpoints.txt"));
        QCOMPARE(yp.trimmed().split('\n').size(), 20);
        QVERIFY(QString::fromUtf8(bytesOf(tmp.path() + "/steel-plastic.inp")).contains("*PLASTIC"));

        QAction *vtp = menuItem(&w, "File", "Export curve as VTK (.vtp)...");
        QVERIFY(vtp && vtp->isEnabled());
        answerFileDialog(tmp.path() + "/ro.vtp");
        vtp->trigger();
        QVERIFY(bytesOf(tmp.path() + "/ro.vtp").contains("<VTKFile type=\"PolyData\""));

        // The curve for a spreadsheet; ".csv" added when the name has none.
        QAction *csv = menuItem(&w, "File", "Export curve as CSV...");
        QVERIFY(csv && csv->isEnabled());
        answerFileDialog(tmp.path() + "/ro-curve");
        csv->trigger();
        const QString table = QString::fromUtf8(bytesOf(tmp.path() + "/ro-curve.csv"));
        QVERIFY2(table.startsWith("# MatterSense "), qPrintable(table.left(200)));
        QVERIFY2(table.contains("\nstrain,stress_Pa,force_N,strain_percent,stress_MPa"),
                 qPrintable(table.left(800)));

        QAction *pmd = menuItem(&w, "File", "Export for Platform MaterialDigital (JSON-LD)...");
        QVERIFY(pmd && pmd->isEnabled());
        answerFileDialog(tmp.path() + "/ro.jsonld");
        pmd->trigger();
        QVERIFY(bytesOf(tmp.path() + "/ro.jsonld").contains("https://w3id.org/pmd/tto/"));
    }

    // Role 1 (2026-12-31): a card typed by hand, with no test. What cannot be
    // is said and outlined and keeps the card from being saved; the line
    // under the buttons says what the card is ready for; the saved card
    // opens again with its units, sources and curve.
    void type_a_material_card_with_no_test()
    {
        QTemporaryDir tmp;
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QVERIFY(said(&w, "No test? Choose Material card on the left"));
        QVERIFY(openItem(&w, "Material card"));
        QVERIFY2(said(&w, "Strength needs stiffness and Poisson's ratio."), "no line says what is needed");
        QVERIFY(!button(&w, "Take from this test...")->isEnabled());

        type(labelled<QLineEdit>(&w, "Name"), "S355 plate");
        auto *stiffness = labelled<QLineEdit>(&w, "Stiffness (E-modulus)");
        QVERIFY(stiffness);
        type(stiffness, "210");
        type(labelled<QLineEdit>(&w, "Density"), "7.85");
        chooseItem(w.findChild<QComboBox *>("cardDensityUnit"), "g/cm^3");
        chooseItem(w.findChild<QComboBox *>("cardDensityKind"), "Datasheet");
        type(w.findChild<QLineEdit *>("cardDensityFrom"), "mill certificate");
        QVERIFY(said(&w, "Strength needs Poisson's ratio."));

        auto *poisson = labelled<QLineEdit>(&w, "Poisson's ratio");
        type(poisson, "0.6");
        QTest::keyClick(poisson, Qt::Key_Return);
        QVERIFY2(said(&w, "Poisson's ratio must be below 0.5"), "nothing says the value cannot be");
        QVERIFY(poisson->property("wanted").toBool());
        shot(&w, "card-problem");
        button(&w, "Save card...")->click();              // no dialog opens: it is refused in words
        QVERIFY(said(&w, "The card was not saved: Poisson's ratio must be below 0.5"));
        type(poisson, "0,3");
        QTest::keyClick(poisson, Qt::Key_Return);
        QVERIFY(!poisson->property("wanted").toBool());
        bool still = false;
        for (QLabel *l : w.findChildren<QLabel *>())
            still = still || (l->isVisible() && l->text().contains("was not saved"));
        QVERIFY2(!still, "still says the card was not saved, after the value was put right");
        QVERIFY(said(&w, "Ready for strength and vibration."));

        auto *curve = labelled<QPlainTextEdit>(&w, "Plastic curve");
        QVERIFY(curve);
        QVERIFY(openItem(&w, "Material card"));
        curve->setPlainText("355\t0\n510\t0.15");         // pasted from a spreadsheet
        QVERIFY(said(&w, "permanent bending"));


        answerFileDialog(tmp.path() + "/s355.FCMat");
        button(&w, "Save card...")->click();
        const QString inp = QString::fromUtf8(bytesOf(tmp.path() + "/s355-material.inp"));
        QVERIFY2(inp.contains("*ELASTIC\n210000, 0.3\n*DENSITY\n7.85e-09\n*PLASTIC\n355, 0\n510, 0.15\n"),
                 qPrintable(inp));
        QVERIFY(said(&w, "Card written in"));

        ms::gui::MainWindow next;
        next.show();
        QVERIFY(QTest::qWaitForWindowExposed(&next));
        QVERIFY(openItem(&next, "Material card"));
        answerFileDialog(tmp.path() + "/s355.FCMat");
        button(&next, "Open card...")->click();
        QCOMPARE(labelled<QLineEdit>(&next, "Density")->text(), QStringLiteral("7.85"));
        QCOMPARE(next.findChild<QComboBox *>("cardDensityUnit")->currentText(), QStringLiteral("g/cm^3"));
        QCOMPARE(next.findChild<QLineEdit *>("cardDensityFrom")->text(), QStringLiteral("mill certificate"));
        QCOMPARE(labelled<QPlainTextEdit>(&next, "Plastic curve")->toPlainText(), QStringLiteral("355, 0\n510, 0.15"));
        QVERIFY(treeItem(&next, "Material card")->text(1) == "S355 plate");
        shot(&next, "card-typed");
    }

    // Role 2: values taken from an analysed test, each with its source. A
    // typed value is only replaced when the user ticks it.
    void take_what_the_test_measured_onto_the_card()
    {
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        followToAnalysis(w);
        if (QTest::currentTestFailed())
            return;
        QVERIFY(openItem(&w, "Material card"));
        type(labelled<QLineEdit>(&w, "Stiffness (E-modulus)"), "210");
        bool seen = false;
        QString now, how;
        answerDialog("Take from this test", [&](QDialog *d) {
            shot(d, "card-take");
            auto *list = d->findChild<QTreeWidget *>();
            QTreeWidgetItem *e = list ? list->topLevelItem(0) : nullptr;
            if (!e || e->text(0) != "Stiffness (E-modulus)" || e->checkState(0) != Qt::Unchecked)
                return false;
            now = e->text(2);
            how = e->text(3);
            return true;
        }, &seen);
        button(&w, "Take from this test...")->click();
        QVERIFY(seen);
        QCOMPARE(now, QStringLiteral("210 GPa"));
        QVERIFY2(how.contains("ISO 6892-1:2019"), qPrintable(how));
        QCOMPARE(labelled<QLineEdit>(&w, "Stiffness (E-modulus)")->text(), QStringLiteral("210"));
        auto *strength = labelled<QLineEdit>(&w, "Tensile strength");
        QCOMPARE(strength->text(), QStringLiteral("500"));
        QCOMPARE(w.findChild<QComboBox *>("cardUltimateTensileStrengthKind")->currentText(), QStringLiteral("Measured"));
        QCOMPARE(labelled<QPlainTextEdit>(&w, "Plastic curve")->toPlainText().split('\n').size(), 20);
        shot(&w, "card-taken");
        // Typed over, it is not that measurement any more.
        type(strength, "510");
        QCOMPARE(w.findChild<QComboBox *>("cardUltimateTensileStrengthKind")->currentText(), QString());
        // The chart is one click away, and the card is still there after.
        QVERIFY(openItem(&w, "Results"));
        QVERIFY(w.chartWidget()->isVisible());
        QVERIFY(openItem(&w, "Material card"));
        QCOMPARE(labelled<QLineEdit>(&w, "Tensile strength")->text(), QStringLiteral("510"));
    }

    // From an instrument's export to a card: opened with its own button, the
    // transition found and drawn, taken onto the card, the card saved.
    void a_dmta_test_becomes_a_material_card()
    {
        QTemporaryDir tmp;
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QVERIFY(openItem(&w, "DMTA"));
        QVERIFY(said(&w, "No DMTA test yet."));
        answerFileDialog(fixture("dmta/dtu-epoxy-1Hz.txt"));
        QTest::mouseClick(w.findChild<QPushButton *>("dmtaOpen"), Qt::LeftButton);
        QCOMPARE(w.findChild<QComboBox *>("dmtaFrequency")->currentText(), QStringLiteral("1 Hz"));
        QVERIFY(treeItem(&w, "Tg"));
        const double tg = treeItem(&w, "Tg")->text(1).section(' ', 0, 0).toDouble();
        QVERIFY2(tg > 63 && tg < 77, qPrintable(treeItem(&w, "Tg")->text(1)));  // below the readme's tan delta peak
        QVERIFY(said(&w, "puts it, the stiffness by temperature"));
        QCOMPARE(w.findChild<QTableWidget *>("dmtaResults")->rowCount(), 7);
        QVERIFY(w.findChild<QTableWidget *>("dmtaResults")->isVisible());
        QTest::qWait(100);
        shot(&w, "dmta");

        // Another temperature for the values.
        auto *at = labelled<QLineEdit>(&w, "Values at (°C)");
        type(at, "60");
        QTest::keyClick(at, Qt::Key_Return);
        QVERIFY2(said(&w, "60") || treeItem(&w, "E'")->text(1) != "2692 MPa", "E' is still that of 23");
        type(at, "23");
        QTest::keyClick(at, Qt::Key_Return);

        answerFileDialog(tmp.path() + "/epoxy.pdf");
        menuItem(&w, "File", "Export report...")->trigger();
        QVERIFY(bytesOf(tmp.path() + "/epoxy.pdf").size() > 10000);
        answerFileDialog(tmp.path() + "/epoxy.svg");
        menuItem(&w, "File", "Export chart...")->trigger();
        QVERIFY(bytesOf(tmp.path() + "/epoxy.svg").contains("<svg"));
        answerFileDialog(tmp.path() + "/epoxy.csv");
        menuItem(&w, "File", "Export curve as CSV...")->trigger();
        QVERIFY(bytesOf(tmp.path() + "/epoxy.csv").contains("storage_modulus_Pa"));

        QVERIFY(openItem(&w, "Material card"));
        type(labelled<QLineEdit>(&w, "Name"), "Blade epoxy");
        type(labelled<QLineEdit>(&w, "Poisson's ratio"), "0.35");
        bool seen = false;
        answerDialog("Take from this test", [&](QDialog *d) {
            shot(d, "dmta-take");
            auto *list = d->findChild<QTreeWidget *>();
            return list && list->topLevelItemCount() == 4;  // stiffness, damping, transition, by temperature
        }, &seen);
        button(&w, "Take from this test...")->click();
        QVERIFY(seen);
        QVERIFY(!labelled<QLineEdit>(&w, "Glass transition")->text().isEmpty());
        QCOMPARE(labelled<QPlainTextEdit>(&w, "Stiffness by temperature")->toPlainText().trimmed().split('\n').first().simplified().left(3), QStringLiteral("-10"));
        shot(&w, "dmta-card");
        answerFileDialog(tmp.path() + "/epoxy.FCMat");
        button(&w, "Save card...")->click();
        QVERIFY(bytesOf(tmp.path() + "/epoxy-material.inp").contains("*ELASTIC"));
    }

    // Opened with "Open data...", a DMTA file is known for what it is; the
    // units it leaves out are asked for, one at a time.
    void a_dmta_file_without_units_is_asked_about()
    {
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        answerFileDialog(fixture("dmta/pla-no-units.txt"));
        QTest::mouseClick(button(&w, "Open data..."), Qt::LeftButton);
        QVERIFY2(banner(&w).contains("unit of the temperature"), qPrintable(banner(&w)));
        chooseItem(labelled<QComboBox>(&w, "Temperature unit"), "°C");
        QVERIFY2(banner(&w).contains("unit of the modulus"), qPrintable(banner(&w)));
        QVERIFY(!menuItem(&w, "File", "Export report...")->isEnabled());
        chooseItem(labelled<QComboBox>(&w, "Modulus unit"), "MPa");
        QVERIFY(treeItem(&w, "Tg"));
        QVERIFY2(treeItem(&w, "E'")->text(1).startsWith("22"), qPrintable(treeItem(&w, "E'")->text(1)));

        // A damaged file: said, and the test shown stays.
        QTemporaryDir tmp;
        QFile bad(tmp.path() + "/bad.csv");
        QVERIFY(bad.open(QIODevice::WriteOnly));
        bad.write("a,b\n1,2\n");
        bad.close();
        answerFileDialog(bad.fileName());
        menuItem(&w, "File", "Open DMTA test...")->trigger();
        QVERIFY(said(&w, "The DMTA test could not be opened"));
        QVERIFY(treeItem(&w, "Tg"));
    }

    void density_from_weighing_goes_on_the_card()
    {
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QVERIFY(openItem(&w, "Material card"));
        bool seen = false;
        answerDialog("Density by weighing", [&](QDialog *d) {
            type(labelled<QLineEdit>(d, "In air (g)"), "78.5");
            type(labelled<QLineEdit>(d, "In water (g)"), "68.5");
            shot(d, "card-weigh");
            return said(d, "7.836 g/cm^3");
        }, &seen);
        button(&w, "Density by weighing...")->click();
        QVERIFY(seen);
        QCOMPARE(labelled<QLineEdit>(&w, "Density")->text(), QStringLiteral("7.836"));
        QVERIFY(w.findChild<QLineEdit *>("cardDensityFrom")->text().contains("68.5 g in water at 20"));
    }

    // Phase 4: a curve digitised with PlotTracer drawn beside the test's
    // own, in the figure, and kept by the record.
    // An Instron Bluehill Universal export (tests/fixtures/instron): the
    // area comes from Bluehill's own results table, the window says the
    // header's dimensions disagree, and Bluehill's results are shown below
    // MatterSense's, set apart, as Bluehill wrote them.
    void open_an_instron_export_and_see_its_own_results_set_apart()
    {
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        chooseProcedure(&w, {"ISO 527-1"});
        if (QTest::currentTestFailed())
            return;
        QVERIFY2(banner(&w).contains("File > Open data"), qPrintable(banner(&w)));
        answerFileDialog(fixture("instron/bluehill-universal-composite.csv"));
        QTest::mouseClick(button(&w, "Open data..."), Qt::LeftButton);

        QVERIFY(openItem(&w, "Specimen"));
        QCOMPARE(labelled<QLineEdit>(&w, "Cross-section S0 (mm2)")->text(), QStringLiteral("30.42"));
        QVERIFY2(said(&w, "do not match"), "the window does not say the header's dimensions disagree with the area");

        QVERIFY2(banner(&w).startsWith("Analysed"), qPrintable(banner(&w)));
        shot(&w, "instron-1-own-results");
        QTableWidget *t = resultsTable(&w);
        QVERIFY(t);
        QCOMPARE(cell(t, "Tensile stress at Tensile strength", 1), QStringLiteral("298.87"));
        QCOMPARE(cell(t, "Tensile stress at Tensile strength", 2), QStringLiteral("MPa"));
        int heading = -1, first = -1;
        for (int r = 0; r < t->rowCount(); ++r) {
            if (t->item(r, 0) && t->item(r, 0)->text().contains("from its own software"))
                heading = r;
            if (t->item(r, 0) && t->item(r, 0)->text() == "sigma_m" && first < 0)
                first = r;
        }
        QVERIFY2(heading > first && first >= 0, "the file's results are not set apart below MatterSense's");
    }

    // A second opinion: BAM's strip with BAM's numbers typed beside ours.
    void type_the_values_someone_reported_and_see_how_they_compare()
    {
        QTemporaryDir dir;
        const QString rec = dir.filePath("bam");
        auto typeReported = [](QTableWidget *t, const QString &result, const QString &text) {
            int column = -1;
            for (int c = 0; c < t->columnCount(); ++c)
                if (t->horizontalHeaderItem(c)->text() == "Reported")
                    column = c;
            for (int r = 0; r < t->rowCount(); ++r) {
                if (!t->item(r, 0) || t->item(r, 0)->text() != result)
                    continue;
                t->scrollToItem(t->item(r, column));
                const QPoint at = t->visualItemRect(t->item(r, column)).center();
                QTest::mouseClick(t->viewport(), Qt::LeftButton, {}, at);
                QTest::mouseDClick(t->viewport(), Qt::LeftButton, {}, at);
                auto *e = t->viewport()->findChild<QLineEdit *>();
                if (!e)
                    return false;
                e->selectAll();
                QTest::keyClicks(e, text);
                QTest::keyClick(e, Qt::Key_Return);
                return true;
            }
            return false;
        };
        {
            ms::gui::MainWindow w;
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            chooseProcedure(&w, {"ISO 6892-1"});
            if (QTest::currentTestFailed())
                return;
            answerFileDialog(fixture("bam-s355/Zx2.csv"));
            QTest::mouseClick(button(&w, "Open data..."), Qt::LeftButton);
            QVERIFY(openItem(&w, "Specimen"));
            auto *shape = labelled<QComboBox>(&w, "Shape");
            QVERIFY(shape);
            shape->setCurrentText("Cross-section area given");
            QVERIFY2(labelled<QLineEdit>(&w, "Cross-section S0 (mm2)"), "no field for the area");
            type(labelled<QLineEdit>(&w, "Cross-section S0 (mm2)"), "120.443771");
            QVERIFY2(banner(&w).startsWith("Analysed"), qPrintable(banner(&w)));
            QTableWidget *t = resultsTable(&w);
            QVERIFY(t);
            QCOMPARE(cell(t, "Rm", 3), QString());
            QVERIFY(typeReported(t, "Rm", "504"));
            QTRY_COMPARE(cell(t, "Rm", 4), QStringLiteral("the same"));
            QVERIFY(typeReported(t, "E", "205 GPa"));
            QTRY_COMPARE(cell(t, "E", 4), QStringLiteral("3.1 % higher"));
            QTRY_VERIFY2(cell(t, "E", 5).contains("usual parts of the curve give"), qPrintable(cell(t, "E", 5)));
            QVERIFY(typeReported(t, "ReH", "374"));
            QTRY_VERIFY2(cell(t, "ReH", 5).contains("MatterSense's ReL"), qPrintable(cell(t, "ReH", 5)));
            // Ours stay as they were, and cannot be typed over.
            QTRY_COMPARE(cell(t, "E", 1), QStringLiteral("198.9"));
            QVERIFY(!(t->item(0, 1)->flags() & Qt::ItemIsEditable));
            QVERIFY(typeReported(t, "Fm", "about 60"));
            QTRY_COMPARE(cell(t, "Fm", 3), QStringLiteral("about 60"));
            QTRY_COMPARE(cell(t, "Fm", 4), QStringLiteral("not read"));
            QVERIFY(typeReported(t, "Fm", " "));
            QTRY_COMPARE(cell(t, "Fm", 3) + cell(t, "Fm", 4), QString());
            auto *from = labelledBeside(&w, "Reported by");
            QVERIFY(from && from->isVisible());
            type(from, "BAM, doi:10.5281/zenodo.6778336");
            QTest::keyClick(from, Qt::Key_Return);
            shot(&w, "second-opinion");
            answerFileDialog(rec);
            menuItem(&w, "File", "Save record...")->trigger();
        }
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        answerFileDialog(rec + "/manifest.msrec");
        menuItem(&w, "File", "Open record...")->trigger();
        QTableWidget *t = resultsTable(&w);
        QVERIFY(t);
        QTRY_COMPARE(cell(t, "E", 3), QStringLiteral("205 GPa"));
        QCOMPARE(labelledBeside(&w, "Reported by")->text(), QStringLiteral("BAM, doi:10.5281/zenodo.6778336"));
    }

    void the_files_own_results_are_compared_at_a_click()
    {
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        chooseProcedure(&w, {"ISO 527-1"});
        if (QTest::currentTestFailed())
            return;
        answerFileDialog(fixture("instron/bluehill-universal-composite.csv"));
        QTest::mouseClick(button(&w, "Open data..."), Qt::LeftButton);
        QVERIFY2(banner(&w).startsWith("Analysed"), qPrintable(banner(&w)));
        QAbstractButton *own = button(&w, "Compare with the file's own");
        QVERIFY(own && own->isVisible());
        QTest::mouseClick(own, Qt::LeftButton);
        QTableWidget *t = resultsTable(&w);
        QCOMPARE(cell(t, "sigma_m", 3), QStringLiteral("298.87 MPa"));
        QVERIFY(!cell(t, "sigma_m", 4).isEmpty());
        QCOMPARE(labelledBeside(&w, "Reported by")->text(), QStringLiteral("the machine's software"));
    }

    void open_a_file_of_specimens_side_by_side_and_choose_one()
    {
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        chooseProcedure(&w, {"ISO 527-1"});
        if (QTest::currentTestFailed())
            return;
        answerFileDialog(fixture("shimadzu/trapezium-side-by-side.csv"));
        QTest::mouseClick(button(&w, "Open data..."), Qt::LeftButton);

        // The banner asks which specimen, and names them; the list says them too.
        QVERIFY2(banner(&w).contains("Choose the specimen to analyse"), qPrintable(banner(&w)));
        auto *which = labelled<QComboBox>(&w, "Specimen in the file");
        QVERIFY(which && which->isVisible());
        // Only that list is outlined, seen in the pixels of its edge and of
        // a list that is not asked about.
        auto outlined = [](QWidget *f) {
            const QImage i = f->grab().toImage();
            int ember = 0;
            for (int x = 0; x < i.width(); ++x)
                for (int y = 0; y < 3; ++y) {
                    const QColor c = i.pixelColor(x, y);
                    ember += c.red() > 200 && c.green() < 140 && c.blue() < 110;
                }
            return ember > i.width() / 2;
        };
        QVERIFY2(outlined(which), "the specimen list is not outlined in the window's pixels");
        QVERIFY2(!outlined(labelled<QComboBox>(&w, "Force column")), "a field nobody asks about is outlined");
        // The file says "sec"; the unit list shows it, and asks for nothing.
        QCOMPARE(labelled<QComboBox>(&w, "Time unit")->currentText(), QStringLiteral("sec"));
        QVERIFY2(which->property("wanted").toBool(), "the specimen list is not the one outlined");
        QCOMPARE(which->findText("1- 2"), 2);
        shot(&w, "shimadzu-1-which-specimen");
        which->setCurrentIndex(which->findText("1- 2"));

        // Then the next step is about something else, and the notes say which
        // specimen this is and how many rows it has.
        QVERIFY2(!banner(&w).contains("Choose the specimen"), qPrintable(banner(&w)));
        QVERIFY2(said(&w, "this is \"1- 2\", its 4579 rows"),
                 "the window does not say which specimen it read");
        QVERIFY(openItem(&w, "Data"));
        // The force list offers "Force" once (the file has it in kN and in N).
        auto *force = labelled<QComboBox>(&w, "Force column");
        QVERIFY(force);
        int forces = 0;
        for (int i = 0; i < force->count(); ++i)
            forces += force->itemData(i).toString() == "Force";
        QCOMPARE(forces, 1);
        QCOMPARE(which->currentText(), QStringLiteral("1- 2"));
    }

    void choose_the_machines_time_column_or_none_on_screen()
    {
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        chooseProcedure(&w, {"ISO 6892-1"});
        if (QTest::currentTestFailed())
            return;
        answerFileDialog(fixture("import/time-unknown-unit.csv"));
        QTest::mouseClick(button(&w, "Open data..."), Qt::LeftButton);

        // The file's "Time" is in ticks: no time is chosen, the notes say
        // why, and the banner is about something else.
        QVERIFY(openItem(&w, "Data"));
        auto *time = labelled<QComboBox>(&w, "Time column");
        QVERIFY(time && time->isVisible());
        QVERIFY(time->currentData().toString().isEmpty());
        QCOMPARE(time->currentText(), QStringLiteral("None"));
        bool said = false;
        for (QLabel *l : w.findChildren<QLabel *>())
            said = said || (l->isVisible() && l->text().contains("\"ticks\""));
        QVERIFY2(said, "the window does not say why the time column was left out");
        QVERIFY2(!banner(&w).contains("time column"), qPrintable(banner(&w)));

        // Choosing it asks for its unit, and names the way out.
        time->setCurrentIndex(time->findData(QStringLiteral("Time")));
        QVERIFY2(banner(&w).contains("unit of the time column \"Time\""), qPrintable(banner(&w)));
        QVERIFY2(banner(&w).contains("no time column"), qPrintable(banner(&w)));
        auto *unit = labelled<QComboBox>(&w, "Time unit");
        QVERIFY(unit && unit->isVisible());
        unit->setCurrentIndex(unit->findText("s"));
        QVERIFY2(!banner(&w).contains("time column"), qPrintable(banner(&w)));
        shot(&w, "time-column-chosen");
    }

    void add_a_plottracer_reference_curve_and_keep_it_in_the_record()
    {
        QTemporaryDir tmp;
        const QString rec = tmp.path() + "/RO-ref";
        {
            ms::gui::MainWindow w;
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            followToAnalysis(w);
            if (QTest::currentTestFailed())
                return;
            QAction *add = menuItem(&w, "File", "Add reference curve (PlotTracer)...");
            QVERIFY(add && add->isEnabled());
            answerFileDialog(fixture("plottracer/curve-export.json"));
            // Then the dialog: the curve and its columns are proposed; check
            // and accept them as a user would.
            QString seen;
            QTimer::singleShot(400, [&seen] {
                auto *d = QApplication::activeModalWidget();
                if (!d || d->objectName() != "referenceDialog") {
                    seen = "no reference dialog";
                    return;
                }
                auto *strain = labelled<QComboBox>(d, "Strain column");
                auto *unit = labelled<QComboBox>(d, "Stress unit");
                seen = (strain ? strain->currentText() : "-") + " | " + (unit ? unit->currentText() : "-");
                QTest::keyClick(d, Qt::Key_Return);
            });
            add->trigger();
            QCOMPARE(seen, QStringLiteral("Strain (%) | MPa"));
            QStringList plots;
            for (vtkIdType i = 0; i < w.chart()->GetNumberOfPlots(); ++i)
                plots << QString::fromStdString(w.chart()->GetPlot(i)->GetLabel());
            QVERIFY2(plots.contains("aluminium-like curve, made up for the fixture (reference)"),
                     qPrintable(plots.join(", ")));
            // Its name is in the tree without pushing the values out of sight.
            QVERIFY(treeItem(&w, "Curve 1"));
            QVERIFY(treeItem(&w, "Curve 1")->text(1).startsWith("aluminium-like"));
            shot(&w, "5-reference");
            answerFileDialog(rec);
            menuItem(&w, "File", "Save record...")->trigger();
        }
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        answerFileDialog(rec + "/manifest.msrec");
        menuItem(&w, "File", "Open record...")->trigger();
        QStringList plots;
        for (vtkIdType i = 0; i < w.chart()->GetNumberOfPlots(); ++i)
            plots << QString::fromStdString(w.chart()->GetPlot(i)->GetLabel());
        QVERIFY2(plots.contains("aluminium-like curve, made up for the fixture (reference)"),
                 qPrintable(plots.join(", ")));
        QVERIFY(!button(&w, "Add them to the record's manifest"));
    }

    void choose_a_curve_from_a_plottracer_file_of_several_graphs()
    {
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        followToAnalysis(w);
        if (QTest::currentTestFailed())
            return;
        QStringList offered;
        QString columns;
        answerFileDialog(fixture("plottracer/several-graphs.json"));
        QTimer::singleShot(400, [&] {
            auto *dlg = QApplication::activeModalWidget();
            if (!dlg || dlg->objectName() != "referenceDialog")
                return;
            const auto lists = dlg->findChildren<QComboBox *>();
            for (int i = 0; i < lists[0]->count(); ++i)
                offered << lists[0]->itemText(i);
            lists[0]->setCurrentText("600 C: steel");
            for (QComboBox *c : lists)
                columns += c->currentText() + " | ";
            QTest::keyClick(dlg, Qt::Key_Return);
        });
        menuItem(&w, "File", "Add reference curve (PlotTracer)...")->trigger();
        QCOMPARE(offered, QStringList({"Room temperature: steel", "Room temperature: copper", "600 C: steel"}));
        QVERIFY2(columns.contains("X | ") && columns.contains("Y | "), qPrintable(columns));
        QCOMPARE(w.session().references.size(), std::size_t(1));
        QCOMPARE(w.session().references[0].stress.back(), 310e6);
        QVERIFY(treeItem(&w, "Curve 1"));
        QCOMPARE(treeItem(&w, "Curve 1")->text(1), QStringLiteral("600 C: steel"));
    }

    // The smallest sizes have a drawing of their own, without the green
    // shoulders. Negative check, 2027-01-01: red with the full logo at 16.
    void the_logo_is_simpler_where_it_is_smallest()
    {
        const auto greens = [](int size) {
            const QImage i = ms::gui::icon("mattersense").pixmap(QSize(size, size), 1.0).toImage();
            int n = 0;
            for (int y = 0; y < i.height(); ++y)
                for (int x = 0; x < i.width(); ++x) {
                    const QColor c = i.pixelColor(x, y);
                    n += c.alpha() > 128 && c.green() > c.red() + 40 && c.green() > c.blue() + 40;
                }
            return n;
        };
        QVERIFY(greens(48) > 50);
        QCOMPARE(greens(16), 0);
    }

    void copy_the_methods_text_for_a_paper()
    {
        ms::gui::MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QAction *methods = menuItem(&w, "File", "Methods text for a paper...");
        QVERIFY(methods && !methods->isEnabled());  // nothing analyzed yet
        followToAnalysis(w);
        if (QTest::currentTestFailed())
            return;
        QVERIFY(methods->isEnabled());
        QApplication::clipboard()->clear();
        QTimer::singleShot(300, [] {
            auto *d = QApplication::activeModalWidget();
            if (!d || d->objectName() != "methodsDialog")
                return;
            shot(d, "methods-text");
            for (auto *b : d->findChildren<QPushButton *>())
                if (b->text().remove('&') == "Copy")
                    QTest::mouseClick(b, Qt::LeftButton);
        });
        methods->trigger();
        const QString text = QApplication::clipboard()->text();
        QVERIFY2(text.contains("the gauge length, 50 mm"), qPrintable(text));
        QVERIFY(said(&w, "methods text is copied"));
    }
};

// Headless however it is started. Run straight from a shell on a Wayland
// desktop, Qt would take WAYLAND_DISPLAY and open every window on the
// user's screen (it did, 2026-11-13, during this file's own negative
// checks). So unless it is already on its private X server, the test
// restarts itself under xvfb-run with Wayland cleared and software GL.
// MS_WALKTHROUGH_ON_DESKTOP=1 is the one way to watch it on purpose.
#ifdef Q_OS_LINUX
static void ensureHeadless(char *argv[])
{
    if (qEnvironmentVariableIsSet("MS_WALKTHROUGH_XVFB")
        || qEnvironmentVariable("MS_WALKTHROUGH_ON_DESKTOP") == "1")
        return;
    qputenv("MS_WALKTHROUGH_XVFB", "1");
    qputenv("QT_QPA_PLATFORM", "xcb");
    qputenv("LIBGL_ALWAYS_SOFTWARE", "1");
    qunsetenv("WAYLAND_DISPLAY");
    std::vector<char *> args{const_cast<char *>("xvfb-run"), const_cast<char *>("-a"),
                             const_cast<char *>("-s"),
                             const_cast<char *>("-screen 0 1600x1000x24")};
    for (char **a = argv; *a; ++a)
        args.push_back(*a);
    args.push_back(nullptr);
    execvp("xvfb-run", args.data());
    // Only reached when xvfb-run cannot be started: refuse rather than
    // fall back to the desktop.
    std::perror("walkthrough: cannot start xvfb-run (install xvfb, or set "
                "MS_WALKTHROUGH_ON_DESKTOP=1 to run on your screen)");
    std::exit(2);
}
#endif

int main(int argc, char *argv[])
{
#ifdef Q_OS_LINUX
    ensureHeadless(argv);
#endif
    // As in the application: VTK's widget needs its surface format set
    // before the QApplication exists.
    QSurfaceFormat::setDefaultFormat(QVTKOpenGLNativeWidget::defaultFormat());
    QApplication app(argc, argv);
    ms::gui::applyLook(app);
    MainWindowWalkthrough test;
    // MS_WALKTHROUGH_PART=2/4: every fourth case from the second on, so that
    // CTest can run the parts side by side. The cases are counted here, from
    // the class itself, so a new one is always in exactly one part. No case
    // needs another to have run: each makes its own window and folders.
    QStringList args = QCoreApplication::arguments();
    const QStringList part = qEnvironmentVariable("MS_WALKTHROUGH_PART").split('/');
    if (part.size() == 2 && args.size() == 1) {
        const QStringList notCases{"initTestCase", "init", "cleanup", "cleanupTestCase"};
        const int which = part[0].toInt(), of = part[1].toInt();
        const QMetaObject *m = test.metaObject();
        int n = 0;
        for (int i = m->methodOffset(); i < m->methodCount(); ++i) {
            const QMetaMethod f = m->method(i);
            const QString name = QString::fromLatin1(f.name());
            if (f.methodType() == QMetaMethod::Slot && !notCases.contains(name) && n++ % of == which - 1)
                args << name;
        }
        if (which < 1 || which > of || args.size() == 1) {
            std::fprintf(stderr, "walkthrough: no part %s\n", qPrintable(part.join('/')));
            return 2;
        }
    }
    return QTest::qExec(&test, args);
}

#include "test_main_window_walkthrough.moc"
