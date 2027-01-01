#pragma once

// Reference curves: curves from elsewhere (a figure in a paper, digitised
// with PlotTracer) drawn beside the test's own for comparison. Never used
// by the analysis; kept in the test record with the file they came from.
//
// PlotTracer's JSON export: {"series": [{"name", "points": [{<axis label>:
// value, ...}], "relation"?}]}. Several graphs exported at once are
// {"graphs": [{"graph", "graphType", "data"}]}, each data an export of its
// own; a graph that holds no curves (a heatmap) is passed over. It records
// axis labels, since 3.0 only "X" and "Y", and no units, so
// which column is strain and which is stress, and their units, are the
// user's to say; guessReferenceColumns() proposes them from the labels.

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <optional>
#include <vector>

namespace ms::core {

struct PlotTracerSeries {
    QString graph;         // which of the file's graphs; empty when it is one
    QString name;
    QStringList columns;   // the axis labels the points are keyed by
    QString relation;      // non-empty for an error-bar series ("upper", ...)
    int points = 0;
    QString shownName() const { return graph.isEmpty() ? name : graph + ": " + name; }
};

struct PlotTracerFile {
    QString path;
    QByteArray sha256;     // hex
    std::vector<PlotTracerSeries> series;
};

std::optional<PlotTracerFile> readPlotTracer(const QString &path, QString *error);

struct ReferenceColumns {
    QString strainColumn, strainUnit;  // unit "%" or "1"
    QString stressColumn, stressUnit;  // "Pa", "kPa", "MPa", "GPa", "N/mm2"
};
ReferenceColumns guessReferenceColumns(const PlotTracerSeries &s);

// The units a reference curve's columns may be in.
QStringList referenceStrainUnits();
QStringList referenceStressUnits();

struct ReferenceCurve {
    QString file;          // where it was read from
    QByteArray sha256;
    QString graph;         // which of the file's graphs; empty when it is one
    QString series;
    QString strainColumn, strainUnit, stressColumn, stressUnit;
    std::vector<double> strain, stress;  // 1 and Pa; points with a gap left out
    QString shownName() const { return graph.isEmpty() ? series : graph + ": " + series; }
};

// The named series as a curve, in SI, or nothing with why. graph: which of
// the file's graphs, when it holds several.
std::optional<ReferenceCurve> readReferenceCurve(const QString &path, const QString &series,
                                                 const QString &strainColumn,
                                                 const QString &strainUnit,
                                                 const QString &stressColumn,
                                                 const QString &stressUnit, QString *error,
                                                 const QString &graph = {});

} // namespace ms::core
