#pragma once

#include "core/Dmta.h"

#include <QByteArray>
#include <QWidget>

#include <optional>

#include <vtkSmartPointer.h>

class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;
class QVTKOpenGLNativeWidget;
class vtkChartXY;
class vtkContextView;

namespace ms::gui {

// A DMTA test: the moduli and tan delta against temperature, in the middle
// of the window. Its choices (inputs()) go in Properties and its results
// (results()) in the Results panel, as for every other test.
class DmtaView : public QWidget
{
    Q_OBJECT

public:
    explicit DmtaView(QWidget *parent = nullptr);

    QWidget *inputs() const { return m_inputs; }
    QTableWidget *results() const { return m_results; }

    // The problem, if the files cannot be used; the test shown then stays.
    // Units the files do not give are asked for in inputs(), no problem.
    QString open(const QStringList &paths);

    bool ready() const { return m_dmta && !m_dmta->samples.empty(); }
    QString fileName() const;   // for the tree; empty when none is open
    QString next() const;       // the one next step, or what was found
    bool wantsUnits() const { return !m_needed.isEmpty(); }
    QStringList notes() const;
    std::vector<ms::core::DmtaLine> lines() const;
    QString baseName() const;   // for a file to be written

    ms::core::TakenFromTest taken(std::optional<double> poisson) const;
    QString csv(const ms::core::CsvFormat &format) const;
    QString reportHtml(const QString &chartSrc) const;
    QByteArray chartSvg(QString *error) const;

signals:
    void changed();
    void openWanted();

private:
    const ms::core::DmtaSample &sample() const;
    double at() const;
    QString read();             // the files again, with the units chosen
    void showSample();          // another sample: its frequencies
    void analyse();
    void showChart();
    void showResults();

    QStringList m_paths, m_needed;
    std::optional<ms::core::Dmta> m_dmta;
    ms::core::DmtaResult m_result;
    bool m_showing = false;

    QWidget *m_inputs = nullptr;
    QFormLayout *m_form = nullptr;
    QLabel *m_file = nullptr, *m_said = nullptr, *m_empty = nullptr;
    QComboBox *m_temperatureUnit = nullptr, *m_modulusUnit = nullptr, *m_frequencyUnit = nullptr;
    QComboBox *m_sample = nullptr, *m_frequency = nullptr;
    QLineEdit *m_at = nullptr, *m_from = nullptr, *m_to = nullptr;
    QTableWidget *m_results = nullptr;
    QVTKOpenGLNativeWidget *m_chart = nullptr;
    vtkSmartPointer<vtkContextView> m_view;
    vtkSmartPointer<vtkChartXY> m_moduli, m_damping;
};

} // namespace ms::gui
