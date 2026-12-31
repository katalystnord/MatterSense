#pragma once

// A second opinion: values someone else reported for this test (a paper,
// the machine's own software) beside MatterSense's, with the difference,
// and what would explain it (docs/specs/results-v1.md, section 8).
//
// Reported values are kept as typed. They never touch the analysis: each
// cause is tried on a copy of it, by the same engine.

#include <QJsonObject>
#include <QString>

#include <optional>
#include <vector>

namespace ms::core {

struct Analysis;
struct Table;

struct ReportedValue {
    QString result;  // the result's id in the procedure: "E", "ReH", ...
    QString value;   // as typed: "205", "2,41e3"
    QString unit;    // as typed; empty: the unit the procedure reports in
};

struct ReportedValues {
    QString from;    // whose they are, in the user's words; may be empty
    std::vector<ReportedValue> values;
};

// "379" or "379 MPa" or "0,2 %": the number as written and its unit.
// Nothing when it is not one number with at most one unit after it.
std::optional<ReportedValue> parseReported(const QString &result, const QString &text);

// The comparison, as results.json holds it under "reported_values":
//   {"from", "values": [{"result", "value", "unit", "status",
//     "si", "difference", "difference_rel", "causes": [{"code", "detail"}],
//     "detail"}]}
// status: "same" (equal within the rounding of either number), "differs",
// "not-determined" (MatterSense has no value), "unreadable".
QJsonObject compareReported(const Analysis &a, const ReportedValues &reported);

// The comparison of one result, or an empty object.
QJsonObject reportedFor(const QJsonObject &results, const QString &id);

// One comparison in words: "0.5 % higher", "the same", or why not.
QString differenceText(const QJsonObject &comparison);

// The values the machine's own software wrote into the file, for the
// results whose names say plainly what they are (Bluehill's results table,
// tension). Only from a table of one row: with several, which row is this
// specimen's is not known. profile: an id or a path, whose results they are
// matched to by what they measure.
ReportedValues reportedInFile(const Table &table, const QString &profile);

} // namespace ms::core
