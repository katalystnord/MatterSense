#pragma once

// DMTA (DMA) tests: an instrument's text export read as storage and loss
// modulus at temperatures and frequencies, analysed (analysis/Dynamic.h),
// and offered to the material card. docs/specs/dmta-v1.md.

#include "analysis/Dynamic.h"
#include "core/MaterialCard.h"

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <optional>
#include <vector>

namespace ms::core {

struct DmtaPoint {
    double temperature = 0;              // C
    std::optional<double> frequency;     // Hz; none when the file has no such column
    double storage = 0, loss = 0;        // Pa
};

struct DmtaSample {
    QString name;                        // as the file has it; may be empty
    bool shear = false;                  // G' and G'', not E' and E''
    std::vector<DmtaPoint> points;       // in the file's order
};

struct DmtaFile {
    QString path;
    QByteArray sha256;                   // hex
};

struct Dmta {
    std::vector<DmtaFile> files;
    std::vector<DmtaSample> samples;
    QStringList notes;                   // what reading decided, in words
};

// Units the file does not state, as the user chose them ("C", "K", "F";
// "MPa", "GPa", "Pa", ...; "Hz", "rad/s"). Ignored where the file says.
struct DmtaUnits {
    QString temperature, modulus, frequency;
};

struct DmtaOrError {
    std::optional<Dmta> dmta;
    QString error;
    // The file is a DMTA file and says too little: "temperature", "modulus",
    // "frequency".
    QStringList unitsNeeded;
};

DmtaOrError parseDmta(const QByteArray &bytes, const DmtaUnits &units = {});
// Several files are one test when they hold the same samples: an
// instrument that writes one file for each temperature or frequency.
DmtaOrError readDmta(const QStringList &paths, const DmtaUnits &units = {});
// Whether the file's columns are those of a DMTA export.
bool looksLikeDmta(const QByteArray &bytes);

// The frequencies of a sample, rising, those within 1 % taken as one.
std::vector<double> dmtaFrequencies(const DmtaSample &s);
// The nearest of them to 1 Hz: the reference frequency of ISO 6721-11.
std::optional<double> dmtaUsualFrequency(const DmtaSample &s);

struct DmtaResult {
    std::optional<double> frequency;
    ms::analysis::DynamicCurve curve;
    ms::analysis::GlassTransition transition;
    ms::analysis::TemperatureRange between;
    QStringList notes;
};
DmtaResult analyseDmta(const DmtaSample &s, std::optional<double> frequency,
                       const ms::analysis::TemperatureRange &between = {});

// "1 Hz"; "frequency not given".
QString dmtaFrequencyText(const std::optional<double> &hz);

struct DmtaLine {
    QString id, name, value, unit, how;  // value empty: how says why there is none
};
// What is reported, in order, with the values at `at` (C).
std::vector<DmtaLine> dmtaLines(const DmtaSample &s, const DmtaResult &r, double at);

// What the test gives a card: stiffness and damping at `at` (C), the glass
// transition, and the stiffness every 10 C, every 2 C where it changes
// fast. A shear test gives the shear
// modulus; its stiffness needs Poisson's ratio.
TakenFromTest takeFromDmta(const Dmta &d, const DmtaSample &s, const DmtaResult &r, double at,
                           std::optional<double> poisson);

QString dmtaCsv(const Dmta &d, const DmtaSample &s, const DmtaResult &r, double at, const CsvFormat &format = {});
// chartSrc: the chart, as an image's source; empty for none.
QString dmtaReportHtml(const Dmta &d, const DmtaSample &s, const DmtaResult &r, double at, const QString &chartSrc);

} // namespace ms::core
