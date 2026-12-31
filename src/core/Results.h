#pragma once

// results.json and results.csv (docs/specs/results-v1.md).
//
// Turns the engine's answer, the profile that asked the question and the
// file it was asked of into the results document: every value with how it
// was made, every gap with its reason, and the analysis's conformity
// stated, never implied (tenet 9).

#include "analysis/Tension.h"
#include "core/Preferences.h"
#include "core/Profile.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace ms::core {

struct SourceInfo {
    QString path;
    QString sha256;
    QString forceColumn, extensionColumn;
    QStringList notes;
    QString fileSpecimen;  // which of the file's specimens side by side; empty when one
};

// A value in SI as the profile reports it: converted to the report unit and
// rounded to the profile's step, as text so the rounding survives.
// Empty when the unit cannot be converted.
QString reportedText(double siValue, const ProfileResult &r);

// validity: the profile's checks as evaluated on this specimen and fixture,
// each {"id", "status": "met" | "not-met" | "not-checked", "detail"}. A
// check not met, or not checked, is a reason the results are not to the
// standard.
QJsonObject resultsJson(const Profile &profile, const ms::analysis::AnalysisResult &result,
                        const SourceInfo &source, const QDateTime &computedUtc,
                        const QJsonArray &validity = {});

// The spreadsheet view: one row per result, in the CSV style given
// (exports-v1 section 3a). A record's results.csv always takes the
// default, as results-v1 section 3 gives it. Empty for a refused style.
QString resultsCsv(const QJsonObject &results, const CsvFormat &format = {});

} // namespace ms::core
