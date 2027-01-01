#pragma once

#include "core/Preferences.h"
#include "core/Session.h"
#include "gui/AnnotatedChart.h"
#include "gui/Look.h"

#include <QMainWindow>

#include <vtkSmartPointer.h>

#include <array>

class QAction;
class QComboBox;
class QDockWidget;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;
class QScrollArea;
class QStackedWidget;
class QTreeWidget;
class QTreeWidgetItem;
class QVTKOpenGLNativeWidget;
class vtkChartXY;
class vtkContextView;

namespace ms::gui {

class CardView;
class DmtaView;

// The analysis window: choose a procedure, open a machine export, say which
// columns are force and displacement, enter the specimen and fixture, read
// the results, export a report, save a record. Tension, compression and
// bending: the procedure's mode decides which fields are shown.
//
// All state and every decision live in ms::core::Session; the window shows
// it, writes the user's edits into it and asks it what to do next. The
// status bar always says the one next step.
//
// Laid out as GridForge is: the Test tree at the left, which is also the
// checklist, with the chosen row's properties under it; the chart in the
// middle; results, notes and messages below it.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // For the walkthrough tests: the chart area, so a test can confirm VTK is
    // really rendering inside Qt rather than merely constructed.
    QVTKOpenGLNativeWidget *chartWidget() const { return m_chart; }
    // The chart item, so a test can find where an edge is drawn and drag it.
    AnnotatedChart *chart() const { return m_chartXY; }

    // File dialogs are the platform's own by default. A walkthrough test
    // turns that off so it can drive Qt's dialog like a user would.
    static void setNativeDialogs(bool on);

    const ms::core::Session &session() const { return m_session; }

public slots:
    void openData();
    void openDmta();
    void openRecord();
    void saveRecord();
    void exportReport();
    void exportChart();
    void showMethods();
    // The material card, with or without a test.
    void showCard();
    void newCard();
    void openCard();
    bool saveCard();
    void takeFromTest();
    void weighDensity();
    void exportVtp();
    void exportCurveCsv();
    void showOptions();
    void addReference();
    void exportPmd();

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void buildActions();
    QWidget *procedurePage();
    QWidget *dataPage();
    QWidget *specimenPage();
    QWidget *resultPage();
    void connectInputs();
    QWidget *buildCenter();
    QWidget *buildResults();
    QWidget *buildNotes();
    void buildDocks();
    void nameDocksOnce();
    void showTree();         // what is given, what is missing, what was found
    void openRow(QTreeWidgetItem *row);  // its properties, its panel
    void showResult();       // the chosen result in Properties
    // A line in Messages. A problem or warning also stands over the chart
    // until the next thing goes well; something done is also said in the
    // status bar for a while.
    void say(const QString &text, Tone tone);
    void showNotices();
    void showWholeCurve();
    void zoomToWindow();
    void setAxes(const std::array<double, 4> &range);  // strain from, to, stress from, to
    void showSession();      // session -> widgets, after a file or record is opened
    void showShapeRows();    // the rows the chosen shape and the procedure's mode need
    void readInputs();       // widgets -> session, after any edit
    void refresh();          // analyse and show the outcome
    void showChart();
    void showResults();
    void readReported(int row);  // the Reported cell of a result -> session
    void addUnlisted();
    void chooseCompliance();
    QString chooseFile(bool save, const QString &caption, const QString &filter,
                       const QString &suggested);
    QStringList chooseFiles(const QString &caption, const QString &filter);
    void showNotes();        // session's notes -> the notes table
    void readNotes();        // the notes table -> session, then redraw
    void addNote(bool span);
    void showWindowFields();
    void readWindowFields();
    QByteArray chartSvg(QString *error = nullptr) const;
    void openDmtaFiles(const QStringList &paths);
    void showDmta();         // its row, its choices and its curves
    void showDmtaRow();
    bool onDmta() const;     // the DMTA test is the one looked at
    void enableExports();    // for the test looked at
    void showCardRow();      // the card's row in the tree
    void cardEdited();
    bool mayLeaveCard();     // asks when the card has edits not saved
    void readCurveFile();
    void showNext();         // the one next step, or what the card is ready for

    ms::core::Session m_session;
    bool m_updating = false;

    HintLabel *m_next = nullptr;
    QLabel *m_notices = nullptr;
    QPushButton *m_addUnlisted = nullptr;

    QLabel *m_file = nullptr;
    QComboBox *m_fileSpecimen = nullptr;  // shown only for a file of several specimens
    QComboBox *m_forceColumn = nullptr, *m_forceUnit = nullptr;
    QComboBox *m_extColumn = nullptr, *m_extUnit = nullptr;
    QComboBox *m_timeColumn = nullptr, *m_timeUnit = nullptr;
    QLabel *m_readNotes = nullptr;
    QFormLayout *m_dataForm = nullptr;
    QPushButton *m_complianceButton = nullptr, *m_clearCompliance = nullptr;
    QLabel *m_complianceFile = nullptr;

    QLineEdit *m_id = nullptr, *m_material = nullptr;
    QComboBox *m_shape = nullptr;
    QFormLayout *m_specForm = nullptr;
    QLineEdit *m_width = nullptr, *m_thickness = nullptr, *m_diameter = nullptr;
    QLineEdit *m_outer = nullptr, *m_inner = nullptr, *m_area = nullptr;
    QLineEdit *m_gauge = nullptr;
    QLineEdit *m_span = nullptr, *m_loadingSpan = nullptr;
    QComboBox *m_deflectionAt = nullptr;
    QLabel *m_s0 = nullptr;

    QComboBox *m_profile = nullptr;
    QString m_profileFile;  // a user profile chosen from a file

    QLabel *m_conformity = nullptr;
    QTableWidget *m_results = nullptr;
    QWidget *m_reportedRow = nullptr;
    QLineEdit *m_reportedFrom = nullptr;
    QPushButton *m_reportedInFile = nullptr;
    QTableWidget *m_notesTable = nullptr;
    QLineEdit *m_windowFrom = nullptr, *m_windowTo = nullptr;
    QPushButton *m_windowReset = nullptr;
    QWidget *m_windowRow = nullptr;
    QLabel *m_flags = nullptr;
    QLabel *m_emptyState = nullptr;

    QVTKOpenGLNativeWidget *m_chart = nullptr;
    vtkSmartPointer<vtkContextView> m_view;
    vtkSmartPointer<AnnotatedChart> m_chartXY;

    QTreeWidget *m_tree = nullptr;
    QTreeWidgetItem *m_procedureRow = nullptr, *m_dataRow = nullptr, *m_specimenRow = nullptr;
    QTreeWidgetItem *m_referencesRow = nullptr, *m_notesRow = nullptr, *m_resultsRow = nullptr;
    QTreeWidgetItem *m_cardRow = nullptr;
    QStackedWidget *m_center = nullptr;   // the chart, or the card
    CardView *m_cardView = nullptr;
    DmtaView *m_dmta = nullptr;
    QTreeWidgetItem *m_dmtaRow = nullptr;
    bool m_dmtaLast = false;              // of the two kinds of test, the one looked at last
    QStackedWidget *m_resultPages = nullptr;
    QLabel *m_units = nullptr;
    QString m_cardPath;                   // the file it was opened from or saved to
    bool m_cardUnsaved = false;
    QString m_cardProblem;                // why it was not saved, while that is so
    QStackedWidget *m_pages = nullptr;
    QScrollArea *m_properties = nullptr;
    QLabel *m_procedureSays = nullptr, *m_resultSays = nullptr;
    QDockWidget *m_resultsDock = nullptr, *m_notesDock = nullptr, *m_messagesDock = nullptr;
    QPlainTextEdit *m_messages = nullptr;
    QWidget *m_noteButtons = nullptr;
    QString m_problem;        // over the chart until something goes well
    QStringList m_said;       // the file's notes and notices already in Messages
    QTreeWidgetItem *m_followed = nullptr;  // where the next step last was
    bool m_hadAnalysis = false;
    bool m_naming = false;
    std::array<double, 4> m_whole{};  // the axes' ranges with the whole curve shown
    std::array<double, 3> m_drawn{};  // the curve they were for: samples, last strain, last stress

    QAction *m_wholeCurve = nullptr, *m_zoomToWindow = nullptr;
    QAction *m_saveRecord = nullptr, *m_exportReport = nullptr, *m_methods = nullptr, *m_exportChart = nullptr;
    QAction *m_saveCard = nullptr, *m_takeFromTest = nullptr, *m_exportVtp = nullptr, *m_exportCurveCsv = nullptr;
    QAction *m_addReference = nullptr, *m_clearReferences = nullptr, *m_exportPmd = nullptr;

    // How exports are written (File > Options), kept between sessions. A
    // file that could not be used is said in the notices, never used.
    ms::core::Preferences m_prefs;
    QString m_prefsProblem;
};

} // namespace ms::gui
