#pragma once

// The material card (docs/specs/material-card-v1.md): every property typed
// by hand or taken from a test, each with where it came from, read from and
// written to a FreeCAD .FCMat file. No Qt widgets here.

#include "core/Exports.h"

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <map>
#include <optional>
#include <vector>

namespace ms::core {

struct CardUnit {
    QString name;        // as offered: "GPa", "g/cm^3"
    double factor = 1;   // SI = value * factor + offset
    double offset = 0;
    QString inFile = {}; // written so, where FreeCAD does not know the name
};

struct CardProperty {
    QString key;         // FreeCAD's own name, or MatterSense's
    QString label;       // as the user reads it
    QString group;       // "General", "Mechanical", "By direction", ...
    QString model;       // FreeCAD's model; "General"; empty: a comment line
    bool text = false;   // words, not a number
    std::vector<CardUnit> units;     // the first is offered first; empty: a plain number
    bool unitInFile = true;          // false: FreeCAD keeps the bare number, in units[0]
    std::optional<double> above, below, least, most;  // limits, in SI
};

const std::vector<CardProperty> &cardProperties();
const CardProperty *cardProperty(const QString &key);

struct CardSource {
    QString kind;        // "", "measured", "datasheet", "handbook" or "note"
    QString text;
    bool empty() const { return kind.isEmpty() && text.isEmpty(); }
};

struct CardValue {
    QString value;       // as typed: "210"; the whole text when not understood
    QString unit;        // one of the property's units
    CardSource source;
    bool understood = true;
};

struct CardAtTemperature {
    double kelvin = 0;
    double youngsModulus = 0;            // Pa
    std::optional<double> poissonRatio;
};

struct MaterialCard {
    QString uuid;        // empty: a new one is made when the card is written
    std::map<QString, CardValue> values;
    Hardening plastic;   // points empty: none
    CardSource plasticSource;
    std::vector<CardAtTemperature> elastic;
    CardSource elasticSource;
    QByteArray original; // the file it was read from, for what is kept unknown

    QString name() const;
    // The value in SI; none when not given or not understood.
    std::optional<double> si(const QString &key) const;
};

// Why this value cannot be on the card, in words; empty when it can. An
// empty value is always fine. A decimal comma is read as a point.
QString cardProblem(const CardProperty &p, const QString &value, const QString &unit);
// Sets, or with an empty value clears; the problem, if any, and then no change.
QString setCardValue(MaterialCard &card, const QString &key, const QString &value,
                     const QString &unit = {}, const CardSource &source = {});

struct CardOrError {
    std::optional<MaterialCard> card;
    QString error;
};
CardOrError parseCard(const QByteArray &yaml);
// The file and, when it is there, <name>-plastic.inp beside it.
CardOrError readCard(const QString &path);
QString writeCard(const MaterialCard &card);

// Rows of "stress strain" (MPa and true plastic strain), separated by
// comma, semicolon, tab or space, comments and a heading skipped; or a
// *PLASTIC block. Hardening::error says what is wrong.
Hardening parsePlastic(const QString &text);

// Rows of temperature (C), stiffness (GPa) and, if known, Poisson's ratio,
// separated as for parsePlastic; sorted by temperature.
struct ElasticRows {
    std::vector<CardAtTemperature> rows;
    QString error;
};
ElasticRows parseElastic(const QString &text);

// The whole material for CalculiX, PrePoMax and Abaqus: mm, N, s, t, K.
QString calculixMaterial(const MaterialCard &card, QString *error);

// "Ready for strength. Vibration needs density. Heat needs conductivity."
QString cardReadiness(const MaterialCard &card);
// Values that contradict each other, in words; empty when none do.
QStringList cardDoubts(const MaterialCard &card);

struct TakenFromTest {
    std::map<QString, CardValue> values;
    Hardening plastic;
    CardSource plasticSource;
    std::vector<CardAtTemperature> elastic;
    CardSource elasticSource;
};
// What this test gives a card. poisson: the card's, for the shear part of a
// bending test's deflection.
TakenFromTest takeFromTest(const Analysis &a, const Specimen &s, const Fixture &f,
                           std::optional<double> poisson);
// Writes all of it into the card; keys in `keep` are left as they are.
void putOnCard(MaterialCard &card, const TakenFromTest &taken, const QStringList &keep = {});
// The keys that have a value on the card and another one in the test
// ("PlasticCurve" and "ElasticProperties" for the curves).
QStringList wouldReplace(const MaterialCard &card, const TakenFromTest &taken);

// The card's files beside each other: <base>.FCMat, and those there is
// data for. The files written, or why not.
struct CardFiles {
    QStringList written;
    QString error;
};
CardFiles saveCard(const MaterialCard &card, const QString &base);

double waterDensity(double celsius);  // kg/m^3, 0 to 40 C
std::optional<double> densityByWeighing(double inAir, double inWater, double waterCelsius);

} // namespace ms::core
