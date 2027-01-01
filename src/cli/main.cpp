#include "core/ApplicationInfo.h"
#include "core/Dmta.h"
#include "core/Import.h"
#include "core/Profile.h"
#include "core/Exports.h"
#include "core/MaterialCard.h"
#include "core/Methods.h"
#include "core/Reported.h"
#include "core/Results.h"
#include "core/Session.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMap>
#include <QTextStream>

#ifdef Q_OS_WIN
#include <fcntl.h>
#include <io.h>
#endif

// ms-analyze: MatterSense's analysis without a window, for scripts and tests.
//
//   ms-analyze --profile iso-6892-1-2019 machine-export.csv
//
// Reads a machine's export, analyses it with a profile, prints the results
// with their conformity, and writes results.json / results.csv on request.
// It drives the same ms::core::Session the window does, so the two cannot
// analyse a file differently; a missing input is refused with the
// session's own words and the option that supplies it.
// Exit status: 0 when the analysis ran (results that could not be
// determined are reported, not errors), 2 for a usage or input error.

namespace {

QTextStream &out()
{
    static QTextStream s(stdout);
    return s;
}

QTextStream &err()
{
    static QTextStream s(stderr);
    return s;
}

int refuse(const QString &why)
{
    err() << "ms-analyze: " << why << "\n";
    err().flush();
    return 2;
}

bool writeFile(const QString &path, const QByteArray &bytes)
{
    if (path == "-") {
#ifdef Q_OS_WIN
        // The same bytes as on every other system: no CR put before each LF
        out().flush();
        std::fflush(stdout);
        _setmode(_fileno(stdout), _O_BINARY);
#endif
        out() << QString::fromUtf8(bytes);
        out().flush();
        return true;
    }
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    return f.write(bytes) == bytes.size();
}

struct DmtaAsked {
    QStringList files;
    QString units, frequency, between, at, sample, csv, report, card, freecad;
    ms::core::CsvFormat format;
};

int analyseDmtaFiles(const DmtaAsked &a)
{
    using namespace ms::core;
    DmtaUnits units;
    for (const QString &u : a.units.split(',', Qt::SkipEmptyParts)) {
        const QString t = u.trimmed();
        if (t == "C" || t == "K" || t == "F")
            units.temperature = t;
        else if (t == "Hz" || t == "rad/s")
            units.frequency = t;
        else if (t == "Pa" || t == "kPa" || t == "MPa" || t == "GPa")
            units.modulus = t;
        else
            return refuse("--units takes C, K or F; Pa, kPa, MPa or GPa; Hz or rad/s, not \"" + t + "\"");
    }
    const DmtaOrError read = readDmta(a.files, units);
    if (!read.dmta)
        return refuse(read.error + (read.unitsNeeded.isEmpty() ? QString() : "; give --units, e.g. \"C,MPa,Hz\""));
    const Dmta &d = *read.dmta;
    const DmtaSample *s = nullptr;
    QStringList names;
    for (const DmtaSample &x : d.samples) {
        names << x.name;
        if (d.samples.size() == 1 || x.name == a.sample)
            s = &x;
    }
    if (!s)
        return refuse("say which sample, --specimen <name>: " + names.join(", "));
    bool ok = true;
    const double at = a.at.isEmpty() ? 23.0 : a.at.toDouble(&ok);
    if (!ok)
        return refuse("--temperature is a number, in C");
    std::optional<double> hz = dmtaUsualFrequency(*s);
    if (!a.frequency.isEmpty()) {
        const double want = a.frequency.toDouble(&ok);
        QStringList have;
        std::optional<double> found;
        for (double f : dmtaFrequencies(*s)) {
            have << QString::number(f, 'g', 3);
            if (ok && std::abs(f - want) <= 0.01 * want)
                found = f;
        }
        if (!found)
            return refuse("--frequency: the file has " + (have.isEmpty() ? QString("none") : have.join(", ") + " Hz"));
        hz = found;
    }
    ms::analysis::TemperatureRange between;
    if (!a.between.isEmpty()) {
        const QStringList p = a.between.split(',');
        bool first = false, second = false;
        const double lo = p.value(0).toDouble(&first), hi = p.value(1).toDouble(&second);
        if (p.size() != 2 || !first || !second || hi <= lo)
            return refuse("--between is two temperatures in C, the lower first, e.g. \"40,120\"");
        between = std::pair{lo, hi};
    }
    const DmtaResult r = analyseDmta(*s, hz, between);
    if (!a.csv.isEmpty() && !writeFile(a.csv, dmtaCsv(d, *s, r, at, a.format).toUtf8()))
        return refuse("cannot write " + a.csv);
    if (!a.report.isEmpty() && !writeFile(a.report, dmtaReportHtml(d, *s, r, at, {}).toUtf8()))
        return refuse("cannot write " + a.report);
    if (!a.freecad.isEmpty()) {
        MaterialCard card;
        if (!a.card.isEmpty()) {
            const CardOrError given = readCard(a.card);
            if (!given.card)
                return refuse(given.error);
            card = *given.card;
            card.uuid.clear();
        }
        const TakenFromTest taken = takeFromDmta(d, *s, r, at, card.si("PoissonRatio"));
        putOnCard(card, taken, wouldReplace(card, taken));
        if (const CardFiles f = saveCard(card, a.freecad); !f.error.isEmpty())
            return refuse(f.error);
    }
    if (a.csv == "-" || a.report == "-")
        return 0;
    QTextStream &o = out();
    o << applicationName() << " " << applicationVersion() << " - DMTA\n";
    for (const DmtaFile &f : d.files)
        o << "File:     " << f.path << "\n          sha256 " << f.sha256 << "\n";
    if (!s->name.isEmpty())
        o << "Sample:   " << s->name << "\n";
    for (const QString &n : d.notes + r.notes)
        o << "          " << n << "\n";
    o << "\nResults\n";
    for (const DmtaLine &l : dmtaLines(*s, r, at))
        o << "  " << l.id.leftJustified(12)
          << (l.value.isEmpty() ? QString("not determined") : (l.value + " " + l.unit).trimmed()).leftJustified(16)
          << l.name << "; " << l.how << "\n";
    o.flush();
    return 0;
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("ms-analyze"));
    QCoreApplication::setApplicationVersion(ms::core::applicationVersion());

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("%1 - %2, headless analysis.")
            .arg(ms::core::applicationName(), ms::core::applicationSubtitle()));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("file"),
                                 QStringLiteral("A delimited text export from a testing machine."));
    const QCommandLineOption specimenOpt("specimen", "Which specimen to analyse, by its title in the file, when the file holds several side by side (Shimadzu Trapezium).", "title");
    const QCommandLineOption profileOpt("profile", "Profile id (see --list-profiles) or a profile file.", "id-or-path");
    const QCommandLineOption listOpt("list-profiles", "List the profiles shipped with MatterSense.");
    const QCommandLineOption forceOpt("force", "Name of the force column (found by name if not given).", "column");
    const QCommandLineOption extOpt("extension", "Name of the extension, deformation or deflection column (found by name if not given).", "column");
    const QCommandLineOption forceUnitOpt("force-unit", "Unit of the force column, if the file does not say (N, kN).", "unit");
    const QCommandLineOption extUnitOpt("extension-unit", "Unit of the extension column, if the file does not say (mm, %).", "unit");
    const QCommandLineOption timeOpt("time", "Name of the machine's time column, kept in a record as t_source_s (found by name if not given; \"none\" for no time).", "column");
    const QCommandLineOption timeUnitOpt("time-unit", "Unit of the time column, if the file does not say (s, ms, min).", "unit");
    const QCommandLineOption areaOpt("area", "Original cross-section S0 with its unit, e.g. \"120.6 mm2\".", "quantity");
    const QCommandLineOption gaugeOpt("gauge-length", "Length the extension or compression is measured over, with its unit: the extensometer's gauge length, or a compression specimen's height between the platens, e.g. \"50 mm\".", "quantity");
    const QCommandLineOption widthOpt("width", "Specimen width, e.g. \"10 mm\" (rectangular specimens, and every bend specimen).", "quantity");
    const QCommandLineOption thicknessOpt("thickness", "Specimen thickness, e.g. \"4 mm\".", "quantity");
    const QCommandLineOption spanOpt("span", "Bending: the support span L, e.g. \"64 mm\".", "quantity");
    const QCommandLineOption loadingSpanOpt("loading-span", "Four-point bending: the distance between the loading points.", "quantity");
    const QCommandLineOption deflectionAtOpt("deflection-at", "Four-point bending: where the deflection was measured, loading-points (the crosshead) or mid-span.", "where");
    const QCommandLineOption complianceOpt("compliance", "A table of force against the machine's own displacement, taken out of the displacement (compression and bending).", "file");
    const QCommandLineOption jsonOpt("json", "Write results.json here (\"-\" for standard output).", "path");
    const QCommandLineOption csvOpt("csv", "Write results.csv here (\"-\" for standard output).", "path");
    const QCommandLineOption freecadOpt("freecad", "Write what the test measured as a material card: <name>.FCMat for FreeCAD and GridForge; from a tensile test also its plastic curve, <name>-yieldpoints.txt and <name>-plastic.inp (true stress against true plastic strain, yield to Rm); and, once the card has Poisson's ratio, the whole material for CalculiX, <name>-material.inp.", "name");
    const QCommandLineOption cardOpt("card", "For --freecad: start from this material card. Its values stay; the test adds those it does not have.", "file");
    const QCommandLineOption recordOpt("record", "Save the test as a record in this new or empty folder.", "folder");
    const QCommandLineOption pmdOpt("pmd", "Tension: write the test as JSON-LD for Platform MaterialDigital (PMDco 3.1.2, TTO 3.0.0).", "path");
    const QCommandLineOption vtpOpt("vtp", "Write the analysed curve as VTK XML PolyData (.vtp), for VTK tools such as GridForge and PyVista.", "path");
    const QCommandLineOption curveCsvOpt("curve-csv", "Write the analysed curve as CSV, one row per sample, for spreadsheets (\"-\" for standard output).", "path");
    const QCommandLineOption csvSepOpt("csv-separator", "For --csv and --curve-csv: comma (the default), semicolon or tab between columns. The window's File > Options are not read here, so a script writes the same file on every machine.", "separator");
    const QCommandLineOption csvDecOpt("csv-decimal", "For --csv and --curve-csv: point (the default) or comma for decimals. A comma needs --csv-separator semicolon or tab.", "mark");
    const QCommandLineOption reportedOpt("reported", "A value someone else reported for this test, to compare: the result's id and the value, with its unit or in the one the profile reports in, e.g. \"E=205 GPa\". Give it once for each value; \"file\" takes those the machine's software wrote in the file.", "id=value");
    const QCommandLineOption reportedFromOpt("reported-from", "Whose the --reported values are, e.g. a paper's DOI.", "text");
    const QCommandLineOption methodsOpt("methods", "Write how the test was analyzed as a text for a paper's methods section (\"-\" for standard output).", "path");
    const QCommandLineOption dmtaOpt("dmta", "The files are a DMTA (DMA) test: storage and loss modulus at temperatures. Several files are one test, such as one file for each temperature. No profile is needed.");
    const QCommandLineOption hzOpt("frequency", "DMTA: the frequency to analyse, in Hz. Without it, the one nearest 1 Hz.", "Hz");
    const QCommandLineOption atOpt("temperature", "DMTA: the temperature, in C, of the stiffness and damping reported. Without it, 23.", "C");
    const QCommandLineOption betweenOpt("between", "DMTA: look for the glass transition between these temperatures, in C, e.g. \"40,120\".", "from,to");
    const QCommandLineOption unitsOpt("units", "DMTA: the units the file does not give, e.g. \"C,MPa,Hz\".", "list");
    const QCommandLineOption reportOpt("report", "DMTA: write the report as HTML here.", "path");
    parser.addOptions({dmtaOpt, hzOpt, atOpt, betweenOpt, unitsOpt, reportOpt});
    parser.addOptions({specimenOpt, profileOpt, listOpt, forceOpt, extOpt, forceUnitOpt, extUnitOpt, timeOpt, timeUnitOpt, areaOpt,
                       gaugeOpt, widthOpt, thicknessOpt, spanOpt, loadingSpanOpt, deflectionAtOpt,
                       complianceOpt, jsonOpt, csvOpt, freecadOpt, cardOpt, vtpOpt, curveCsvOpt, csvSepOpt, csvDecOpt,
                       pmdOpt, recordOpt, reportedOpt, reportedFromOpt, methodsOpt});
    parser.process(app);

    // The CSV style, checked before any work is done.
    ms::core::CsvFormat csvFormat;
    if (parser.isSet(csvSepOpt)) {
        const QString v = parser.value(csvSepOpt);
        csvFormat.separator = v == "comma" ? QChar(',') : v == "semicolon" ? QChar(';')
                              : v == "tab" ? QChar('\t') : QChar('?');
        if (csvFormat.separator == '?')
            return refuse("--csv-separator is comma, semicolon or tab, not \"" + v + "\"");
    }
    if (parser.isSet(csvDecOpt)) {
        const QString v = parser.value(csvDecOpt);
        csvFormat.decimal = v == "point" ? QChar('.') : v == "comma" ? QChar(',') : QChar('?');
        if (csvFormat.decimal == '?')
            return refuse("--csv-decimal is point or comma, not \"" + v + "\"");
    }
    if (const QString why = ms::core::csvFormatProblem(csvFormat); !why.isEmpty())
        return refuse(why);

    if (parser.isSet(listOpt)) {
        for (const QString &id : ms::core::shippedProfiles()) {
            const auto p = ms::core::loadProfile(id);
            out() << id << "  " << (p.profile ? p.profile->title : p.error) << "\n";
        }
        return 0;
    }

    const QStringList files = parser.positionalArguments();
    if (parser.isSet(dmtaOpt)) {
        if (files.isEmpty())
            return refuse("give the DMTA test's file or files; see --help");
        if (parser.isSet(cardOpt) && !parser.isSet(freecadOpt))
            return refuse("give --freecad with --card: the name of the card to write");
        return analyseDmtaFiles({files, parser.value(unitsOpt), parser.value(hzOpt), parser.value(betweenOpt),
                                 parser.value(atOpt), parser.value(specimenOpt), parser.value(csvOpt),
                                 parser.value(reportOpt), parser.value(cardOpt), parser.value(freecadOpt), csvFormat});
    }
    if (files.size() != 1)
        return refuse("give exactly one file to analyse; see --help");
    if (!parser.isSet(profileOpt))
        return refuse("say which profile to analyse with, --profile <id>; shipped: "
                      + ms::core::shippedProfiles().join(", "));

    const auto prof = ms::core::loadProfile(parser.value(profileOpt));
    if (!prof.profile)
        return refuse(prof.error);
    const ms::core::Profile &profile = *prof.profile;

    ms::core::Session session;
    session.profile = parser.value(profileOpt);
    if (const QString e = session.openData(files.front(), parser.value(specimenOpt)); !e.isEmpty())
        return refuse(e);
    const ms::core::Table &table = *session.table();

    if (parser.isSet(forceOpt))
        session.mapping.forceColumn = parser.value(forceOpt);
    if (parser.isSet(extOpt))
        session.mapping.extensionColumn = parser.value(extOpt);
    if (parser.isSet(forceUnitOpt))
        session.mapping.forceUnit = parser.value(forceUnitOpt);
    if (parser.isSet(extUnitOpt))
        session.mapping.extensionUnit = parser.value(extUnitOpt);
    if (parser.isSet(timeOpt)) {
        const QString t = parser.value(timeOpt);
        session.mapping.timeColumn = t == "none" ? QString() : t;
        if (!session.mapping.timeColumn.isEmpty())
            session.mapping.timeUnit = ms::core::columnUnit(table, t);
    }
    if (parser.isSet(timeUnitOpt))
        session.mapping.timeUnit = parser.value(timeUnitOpt);

    auto length = [&](const QCommandLineOption &o, std::optional<double> &into) -> QString {
        if (!parser.isSet(o))
            return {};
        into = ms::core::parseQuantity(parser.value(o), "length");
        return into ? QString() : "--" + o.names().front() + " needs a number and a length unit, e.g. \"50 mm\"";
    };
    if (parser.isSet(areaOpt)) {
        session.specimen.shape = ms::core::Specimen::Shape::GivenArea;
        session.specimen.area = ms::core::parseQuantity(parser.value(areaOpt), "area");
        if (!session.specimen.area)
            return refuse("--area needs a number and an area unit, e.g. \"120.6 mm2\"");
    }
    if (parser.isSet(widthOpt) || parser.isSet(thicknessOpt)) {
        if (parser.isSet(areaOpt))
            return refuse("give --area, or --width and --thickness, not both");
        session.specimen.shape = ms::core::Specimen::Shape::Rectangular;
    }
    for (const QString &e : {length(widthOpt, session.specimen.width),
                             length(thicknessOpt, session.specimen.thickness),
                             length(gaugeOpt, session.specimen.gaugeLength),
                             length(spanOpt, session.fixture.span),
                             length(loadingSpanOpt, session.fixture.loadingSpan)})
        if (!e.isEmpty())
            return refuse(e);
    if (parser.isSet(deflectionAtOpt)) {
        const QString at = parser.value(deflectionAtOpt);
        if (at == "loading-points")
            session.fixture.deflectionAt = ms::core::Fixture::DeflectionAt::LoadingPoints;
        else if (at == "mid-span")
            session.fixture.deflectionAt = ms::core::Fixture::DeflectionAt::Midspan;
        else
            return refuse("--deflection-at is loading-points or mid-span");
    }
    if (parser.isSet(complianceOpt))
        if (const QString e = session.setCompliance(parser.value(complianceOpt)); !e.isEmpty())
            return refuse(e);

    const ms::core::Step step = session.next();
    if (!step.ready) {
        static const QMap<QString, QString> option{
            {"forceColumn", "--force"},
            {"forceUnit", "--force-unit"},
            {"extensionColumn", "--extension"},
            {"extensionUnit", "--extension-unit"},
            {"specimen", "--area, or --width and --thickness"},
            {"gaugeLength", "--gauge-length"},
            {"span", "--span"},
            {"loadingSpan", "--loading-span"},
            {"deflectionAt", "--deflection-at loading-points or mid-span"},
            {"compliance", "--compliance"},
            {"fileSpecimen", "--specimen"},
        };
        return refuse(QString("give %1: %2").arg(option.value(step.field, "the missing input"), step.text));
    }
    for (const QString &text : parser.values(reportedOpt)) {
        if (text == "file") {
            const auto own = ms::core::reportedInFile(table, session.profile);
            if (own.values.empty())
                return refuse("--reported file: the file has no results of its own that MatterSense can match to a result");
            session.reported = own;
            continue;
        }
        const QString id = text.section('=', 0, 0).trimmed();
        const auto v = ms::core::parseReported(id, text.section('=', 1));
        QStringList ids;
        for (const auto &r : profile.results)
            ids << r.id;
        if (!ids.contains(id) || !v)
            return refuse("--reported takes a result and a value, e.g. \"" + ids.value(0) + "=205 GPa\"; the results are "
                          + ids.join(", "));
        session.reported.values.push_back(*v);
    }
    if (parser.isSet(reportedFromOpt))
        session.reported.from = parser.value(reportedFromOpt);
    if (!session.analyse())
        return refuse("the analysis did not run: " + session.next().text);
    const QJsonObject doc = session.analysis()->doc;
    QStringList notes;
    for (const QJsonValue &v : doc.value("source").toObject().value("notes").toArray())
        notes << v.toString();

    if (parser.isSet(jsonOpt)
        && !writeFile(parser.value(jsonOpt), QJsonDocument(doc).toJson(QJsonDocument::Indented)))
        return refuse("cannot write " + parser.value(jsonOpt));
    if (parser.isSet(csvOpt) && !writeFile(parser.value(csvOpt), ms::core::resultsCsv(doc, csvFormat).toUtf8()))
        return refuse("cannot write " + parser.value(csvOpt));
    if (parser.isSet(cardOpt) && !parser.isSet(freecadOpt))
        return refuse("give --freecad with --card: the name of the card to write");
    if (parser.isSet(freecadOpt)) {
        ms::core::MaterialCard card;
        if (parser.isSet(cardOpt)) {
            const ms::core::CardOrError given = ms::core::readCard(parser.value(cardOpt));
            if (!given.card)
                return refuse(given.error);
            card = *given.card;
            card.uuid.clear();  // written as a card of its own
        }
        const auto taken = ms::core::takeFromTest(*session.analysis(), session.specimen, session.fixture,
                                                  card.si("PoissonRatio"));
        ms::core::putOnCard(card, taken, ms::core::wouldReplace(card, taken));
        const ms::core::CardFiles files = ms::core::saveCard(card, parser.value(freecadOpt));
        if (!files.error.isEmpty())
            return refuse(files.error);
        if (card.plastic.points.empty() && session.mode() == "tension")
            err() << "ms-analyze: card written; no hardening curve: "
                  << ms::core::hardeningCurve(*session.analysis()).error << "\n";
    }
    if (parser.isSet(recordOpt))
        if (const QString e = session.saveRecord(parser.value(recordOpt)); !e.isEmpty())
            return refuse("no record: " + e);
    if (parser.isSet(pmdOpt)) {
        QString error;
        const QString ld = ms::core::pmdJsonLd(*session.analysis(), session.specimen, &error);
        if (ld.isEmpty())
            return refuse("no JSON-LD: " + error);
        if (!writeFile(parser.value(pmdOpt), ld.toUtf8()))
            return refuse("cannot write " + parser.value(pmdOpt));
    }
    if (parser.isSet(vtpOpt) && !writeFile(parser.value(vtpOpt), ms::core::curveVtp(*session.analysis()).toUtf8()))
        return refuse("cannot write " + parser.value(vtpOpt));
    if (parser.isSet(curveCsvOpt)
        && !writeFile(parser.value(curveCsvOpt), ms::core::curveCsv(*session.analysis(), csvFormat).toUtf8()))
        return refuse("cannot write " + parser.value(curveCsvOpt));
    if (parser.isSet(methodsOpt) && !writeFile(parser.value(methodsOpt), ms::core::methodsText(session).toUtf8()))
        return refuse("cannot write " + parser.value(methodsOpt));
    if (parser.value(methodsOpt) == "-" || parser.value(jsonOpt) == "-" || parser.value(csvOpt) == "-" || parser.value(curveCsvOpt) == "-")
        return 0;  // standard output carries the document; no table around it

    // --- The human view ----------------------------------------------------------
    QTextStream &o = out();
    o << ms::core::applicationName() << " " << ms::core::applicationVersion() << " - "
      << ms::core::applicationSubtitle() << "\n";
    o << "Profile:  " << profile.id << " " << profile.profileVersion << " (" << profile.title << ")"
      << (profile.shipped ? "" : ", NOT shipped with MatterSense") << "\n";
    o << "File:     " << table.path << "\n";
    o << "          sha256 " << table.sha256 << "\n";
    for (const QString &n : notes)
        o << "          " << n << "\n";

    const QJsonObject conf = doc.value("conformity").toObject();
    o << "\nConformity: " << conf.value("status").toString().toUpper()
      << " (results follow the profile's method but are not to the standard):\n";
    for (const QJsonValue &v : conf.value("reasons").toArray()) {
        QString d = v.toObject().value("detail").toString();
        const int colon = d.indexOf("standard's text: ");
        if (colon > 0)
            d = d.left(colon + int(QString("standard's text").size())) + " (listed in results.json)";
        o << "  - " << d << "\n";
    }

    o << "\nResults\n";
    for (const QJsonValue &v : doc.value("results").toArray()) {
        const QJsonObject r = v.toObject();
        o << "  " << r.value("id").toString().leftJustified(12);
        if (r.value("status").toString() == "determined") {
            const QJsonObject rep = r.value("reported").toObject();
            o << (rep.value("value").toString() + " " + rep.value("unit").toString()).leftJustified(14)
              << r.value("how").toObject().value("primitive").toString();
        } else {
            o << "not determined: " << r.value("reason").toString();
        }
        o << "\n";
    }
    const QJsonObject reported = doc.value("reported_values").toObject();
    if (!reported.isEmpty()) {
        const QString from = reported.value("from").toString();
        o << "\nReported" << (from.isEmpty() ? QString() : " by " + from) << ", beside MatterSense's\n";
        for (const QJsonValue &v : reported.value("values").toArray()) {
            const QJsonObject r = v.toObject();
            o << "  " << r.value("result").toString().leftJustified(12)
              << (r.value("value").toString() + " " + r.value("unit").toString()).leftJustified(14)
              << ms::core::differenceText(r) << "\n";
            for (const QJsonValue &w : r.value("causes").toArray())
                o << "              - " << w.toObject().value("detail").toString() << "\n";
            if (r.contains("detail"))
                o << "              - " << r.value("detail").toString() << "\n";
        }
    }
    const QJsonArray own = doc.value("source_results").toArray();
    if (!own.isEmpty()) {
        o << "\nResults in the file, from its own software (as written; not MatterSense's, not "
             "checked)\n";
        for (const QJsonValue &v : own) {
            const QJsonObject r = v.toObject();
            o << "  " << (r.value("value").toString() + " " + r.value("unit").toString()).leftJustified(14)
              << r.value("name").toString() << "  (" << r.value("table").toString() << ", row "
              << r.value("row").toString() << ")\n";
        }
    }
    const QJsonArray flags = doc.value("flags").toArray();
    if (!flags.isEmpty()) {
        o << "\nFlags\n";
        for (const QJsonValue &f : flags)
            o << "  - " << f.toString() << "\n";
    }
    o.flush();
    return 0;
}
