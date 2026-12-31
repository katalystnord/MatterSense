// Profiles in, results documents out (profile-v1.md, results-v1.md).

#include "core/Import.h"
#include "core/Profile.h"
#include "core/Results.h"
#include "check.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>

#include <cmath>
#include <functional>
#include <tuple>

using namespace ms::core;

#ifndef MS_FIXTURES
#error "MS_FIXTURES must point at tests/fixtures"
#endif

static QString fixture(const char *rel) { return QString(MS_FIXTURES) + "/" + rel; }

static QJsonObject resultById(const QJsonObject &doc, const QString &id)
{
    for (const QJsonValue &v : doc.value("results").toArray())
        if (v.toObject().value("id").toString() == id)
            return v.toObject();
    return {};
}

MS_CASE(both_shipped_profiles_are_compiled_in)
{
    const QStringList ids = shippedProfiles();
    MS_CHECK(ids.contains("iso-6892-1-2019"));
    MS_CHECK(ids.contains("iso-527-1-2019"));
}

MS_CASE(metals_profile_fills_the_engine_method)
{
    const auto r = loadProfile("iso-6892-1-2019");
    MS_REQUIRE(r.profile.has_value());
    const auto &m = r.profile->method;
    MS_CHECK(r.profile->shipped);
    MS_CHECK(m.modulusAxis == ms::analysis::TensionMethod::Axis::Stress);
    MS_NEAR(m.modulusFrom, 0.10, 0);
    MS_NEAR(m.modulusTo, 0.40, 0);
    MS_NEAR(m.modulusReferenceOffset, 0.002, 0);
    MS_CHECK(m.proofOffsets.size() == 1);
    MS_CHECK(m.yieldPoint);
    MS_NEAR(m.yieldMaxPlastic, 0.01, 0);
    MS_CHECK(!m.lowerYieldIgnoresTransient);
    MS_NEAR(m.fractureRatio, 5.0, 0);
    MS_NEAR(m.fractureMinDrop, 0.10, 0);
    MS_CHECK(m.strainFromElasticLine);
}

MS_CASE(plastics_profile_uses_a_strain_window_and_the_recorded_zero)
{
    const auto r = loadProfile("iso-527-1-2019");
    MS_REQUIRE(r.profile.has_value());
    const auto &m = r.profile->method;
    MS_CHECK(m.modulusAxis == ms::analysis::TensionMethod::Axis::Strain);
    MS_NEAR(m.modulusFrom, 0.0005, 0);
    MS_NEAR(m.modulusTo, 0.0025, 0);
    MS_CHECK(!m.yieldPoint);
    MS_CHECK(!m.strainFromElasticLine);
    MS_CHECK(m.proofOffsets.empty());
}

MS_CASE(a_profile_naming_the_wrong_primitive_is_refused_and_says_which)
{
    const auto r = loadProfile(fixture("profiles/bad-primitive.json"));
    MS_CHECK(!r.profile.has_value());
    MS_CHECK(r.error.contains("first-local-maximum"));
    MS_CHECK(r.error.contains("sigma_m"));
}

MS_CASE(an_unknown_profile_lists_the_shipped_ones)
{
    const auto r = loadProfile("iso-0000");
    MS_CHECK(!r.profile.has_value());
    MS_CHECK(r.error.contains("iso-6892-1-2019"));
}

MS_CASE(every_parameter_is_listed_with_whether_it_is_confirmed)
{
    const auto r = loadProfile("iso-6892-1-2019");
    MS_REQUIRE(r.profile.has_value());
    bool window = false, offsetConfirmed = false;
    for (const auto &u : r.profile->parameters) {
        if (u.path == "results.E.method.window.from" && !u.confirmed)
            window = true;
        if (u.path == "results.Rp0.2.method.offset" && u.confirmed)
            offsetConfirmed = true;
    }
    MS_CHECK(window);
    MS_CHECK(offsetConfirmed);
}

MS_CASE(reported_values_are_converted_rounded_and_kept_as_text)
{
    ProfileResult mpa{"Rp0.2", "", "", "Rp0.2", "Pa", "offset-intersection", "MPa", 1};
    MS_CHECK(reportedText(309.73e6, mpa) == "310");
    ProfileResult pct{"A", "", "", "A", "1", "break", "%", 0.5};
    MS_CHECK(reportedText(0.4123, pct) == "41.0");
    MS_CHECK(reportedText(0.4126, pct) == "41.5");
    ProfileResult gpa{"E", "", "", "E", "Pa", "linear-fit", "GPa", 0.1};
    MS_CHECK(reportedText(213.24e9, gpa) == "213.2");
    ProfileResult bad{"E", "", "", "E", "Pa", "linear-fit", "furlong", 0.1};
    MS_CHECK(reportedText(1.0, bad).isEmpty());
}

MS_CASE(results_document_states_conformity_and_how_each_value_was_made)
{
    const auto prof = loadProfile("iso-6892-1-2019");
    MS_REQUIRE(prof.profile.has_value());
    const auto table = readTable(fixture("synthetic/ro-continuous.csv"));
    MS_REQUIRE(table.table.has_value());
    TensionMapping map;
    map.area = 78.54e-6;
    map.gaugeLength = 0.05;
    const auto imp = toTension(*table.table, map);
    MS_REQUIRE(imp.error.isEmpty());
    const auto res = ms::analysis::analyseTension(imp.input, prof.profile->method);
    const QJsonObject doc = resultsJson(*prof.profile, res,
                                        {table.table->path, QString::fromLatin1(table.table->sha256),
                                         imp.forceColumn, imp.extensionColumn, imp.notes},
                                        QDateTime::currentDateTimeUtc());

    MS_CHECK(doc.value("format").toString() == "tensense-results");
    const QJsonObject conf = doc.value("conformity").toObject();
    MS_CHECK(conf.value("status").toString() == "aligned");
    QStringList codes;
    for (const QJsonValue &v : conf.value("reasons").toArray())
        codes << v.toObject().value("code").toString();
    MS_CHECK(codes.contains("unconfirmed-parameter"));
    MS_CHECK(codes.contains("no-force-calibration"));
    MS_CHECK(!codes.contains("user-profile"));

    const QJsonObject rp = resultById(doc, "Rp0.2");
    MS_CHECK(rp.value("status").toString() == "determined");
    MS_NEAR(rp.value("value").toDouble(), 300e6, 0.05e6);
    MS_CHECK(rp.value("reported").toObject().value("value").toString() == "300");
    MS_CHECK(rp.value("how").toObject().value("primitive").toString() == "offset-intersection");

    const QJsonObject e = resultById(doc, "E");
    MS_CHECK(e.value("how").toObject().value("samples").toObject().value("n").toInt() > 3);
    MS_CHECK(e.value("how").toObject().value("statistics").toObject().contains("r2"));

    // No yield point on a continuous curve: null with a reason, never 0.
    const QJsonObject reh = resultById(doc, "ReH");
    MS_CHECK(reh.value("status").toString() == "not-determined");
    MS_CHECK(reh.value("value").isNull());
    MS_CHECK(!reh.value("reason").toString().isEmpty());

    const QString csv = resultsCsv(doc);
    MS_CHECK(csv.startsWith("id,symbol,status,value,unit,reported_value"));
    MS_CHECK(csv.contains("Rp0.2,R_p0.2,determined,"));
    MS_CHECK(csv.contains("ReH,R_eH,not-determined,,Pa,,,,,aligned,"));
}

// tests/fixtures/profiles/ were written before the rename (2026-11-15) and
// say "tenforge-profile"; they stay so, and must still load.
MS_CASE(a_profile_written_under_the_old_name_tenforge_still_loads)
{
    const auto prof = loadProfile(fixture("profiles/user-polymer.json"));
    MS_CHECK(prof.error.isEmpty());
    MS_CHECK(prof.profile.has_value());
}

// The same for the name after that, TenSense (until 2026-12-31).
MS_CASE(a_profile_written_under_the_old_name_tensense_still_loads)
{
    QFile f(fixture("profiles/user-polymer.json"));
    MS_REQUIRE(f.open(QIODevice::ReadOnly));
    QTemporaryDir dir;
    QFile w(dir.filePath("mine.json"));
    MS_REQUIRE(w.open(QIODevice::WriteOnly));
    w.write(f.readAll().replace("tenforge-profile", "tensense-profile"));
    w.close();
    const auto prof = loadProfile(w.fileName());
    MS_CHECK(prof.error.isEmpty());
    MS_CHECK(prof.profile.has_value());
}

MS_CASE(the_shipped_profiles_say_mattersense)
{
    for (const QString &id : shippedProfiles()) {
        QFile f(QStringLiteral(MS_FIXTURES "/../../profiles/") + id + ".json");
        MS_REQUIRE(f.open(QIODevice::ReadOnly));
        MS_CHECK(QJsonDocument::fromJson(f.readAll()).object().value("format").toString()
                 == "mattersense-profile");
    }
}

MS_CASE(a_user_profile_is_labelled_as_not_shipped)
{
    const auto prof = loadProfile(fixture("profiles/user-polymer.json"));
    MS_REQUIRE(prof.profile.has_value());
    MS_CHECK(!prof.profile->shipped);
    const auto table = readTable(fixture("synthetic/polymer.csv"));
    MS_REQUIRE(table.table.has_value());
    TensionMapping map;
    map.area = 40e-6;
    map.gaugeLength = 0.075;
    const auto imp = toTension(*table.table, map);
    const auto res = ms::analysis::analyseTension(imp.input, prof.profile->method);
    const QJsonObject doc = resultsJson(*prof.profile, res, {}, QDateTime::currentDateTimeUtc());
    bool user = false;
    for (const QJsonValue &v : doc.value("conformity").toObject().value("reasons").toArray())
        user = user || v.toObject().value("code").toString() == "user-profile";
    MS_CHECK(user);
    MS_NEAR(resultById(doc, "Et").value("value").toDouble(), 2.5e9, 1e3);
}

// --- Compression and bending (Phase 3) -----------------------------------------

namespace {

// A profile file made from a shipped one with one change, to show what the
// loader refuses.
QString variant(const QTemporaryDir &dir, const QString &shipped,
                const std::function<void(QJsonObject &)> &change)
{
    QFile in(":/profiles/" + shipped + ".json");
    if (!in.open(QIODevice::ReadOnly))
        return {};
    QJsonObject root = QJsonDocument::fromJson(in.readAll()).object();
    change(root);
    const QString path = dir.filePath("variant.json");
    QFile out(path);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return {};
    out.write(QJsonDocument(root).toJson());
    return path;
}

const ms::analysis::CurveRequest *request(const Profile &p, const std::string &id)
{
    for (const auto &q : p.curve.requests)
        if (q.id == id)
            return &q;
    return nullptr;
}

} // namespace

MS_CASE(compression_and_bending_profiles_are_shipped_with_their_modes)
{
    const std::vector<std::tuple<QString, QString, QString>> want{
        {"iso-178-2019", "flexure", "three-point"},
        {"iso-14125-1998-three-point", "flexure", "three-point"},
        {"iso-14125-1998-four-point", "flexure", "four-point"},
        {"iso-604-2002", "compression", "platens"},
        {"iso-844-2021", "compression", "platens"}};
    for (const auto &[id, mode, fixture] : want) {
        const auto p = loadProfile(id);
        if (!p.profile) {
            ms::test::fail(__FILE__, __LINE__, (id + ": " + p.error).toStdString());
            continue;
        }
        MS_CHECK(p.profile->mode == mode);
        MS_CHECK(p.profile->fixture == fixture);
        MS_CHECK(!p.profile->designation.isEmpty());
    }
}

MS_CASE(flexure_profile_fills_the_curve_method)
{
    const auto p = loadProfile("iso-178-2019");
    MS_REQUIRE(p.profile.has_value());
    const auto &c = p.profile->curve;
    MS_CHECK(c.zero == ms::analysis::CurveMethod::Zero::AsRecorded);
    MS_CHECK(c.modulus == ms::analysis::CurveMethod::Modulus::StrainWindow);
    MS_NEAR(c.modulusFrom, 0.0005, 1e-15);
    MS_NEAR(c.modulusTo, 0.0025, 1e-15);
    MS_REQUIRE(request(*p.profile, "Ef") != nullptr);
    MS_CHECK(request(*p.profile, "Ef")->quantity == ms::analysis::CurveQuantity::Modulus);
    MS_REQUIRE(request(*p.profile, "sigma_fC") != nullptr);
    MS_CHECK(request(*p.profile, "sigma_fC")->quantity == ms::analysis::CurveQuantity::StressAtStrain);
    bool fc = false;
    for (const auto &r : p.profile->results)
        if (r.id == "sigma_fC") {
            fc = true;
            MS_NEAR(r.deflectionPerThickness, 1.5, 1e-15);
            MS_CHECK(r.key == "sigma_fC");
        }
    MS_CHECK(fc);
    MS_REQUIRE(p.profile->validity.size() == 1);
    MS_CHECK(p.profile->validity[0].numerator == "span");
    MS_NEAR(p.profile->validity[0].min, 15.0, 1e-15);
    MS_NEAR(p.profile->validity[0].max, 17.0, 1e-15);
}

MS_CASE(foam_profile_counts_from_the_steepest_line)
{
    const auto p = loadProfile("iso-844-2021");
    MS_REQUIRE(p.profile.has_value());
    const auto &c = p.profile->curve;
    MS_CHECK(c.zero == ms::analysis::CurveMethod::Zero::ElasticLine);
    MS_CHECK(c.modulus == ms::analysis::CurveMethod::Modulus::MaxSlope);
    MS_NEAR(c.maxSlopeWidth, 0.01, 1e-15);
    MS_REQUIRE(request(*p.profile, "sigma_m") != nullptr);
    MS_NEAR(request(*p.profile, "sigma_m")->at, 0.10, 1e-15);
    MS_NEAR(request(*p.profile, "sigma_10")->at, 0.10, 1e-15);
}

MS_CASE(a_curve_profile_that_cannot_run_is_refused_and_says_why)
{
    QTemporaryDir dir;
    // A tension quantity in a flexure profile.
    auto a = loadProfile(variant(dir, "iso-178-2019", [](QJsonObject &r) {
        QJsonArray rs = r["results"].toArray();
        QJsonObject x = rs[0].toObject();
        x["quantity"] = "Rm";
        rs[0] = x;
        r["results"] = rs;
    }));
    MS_CHECK(!a.profile);
    MS_CHECK(a.error.contains("Rm"));
    // Counting strain from the elastic line needs a modulus.
    auto b = loadProfile(variant(dir, "iso-844-2021", [](QJsonObject &r) {
        QJsonArray rs = r["results"].toArray();
        rs.removeAt(0);
        r["results"] = rs;
    }));
    MS_CHECK(!b.profile);
    MS_CHECK(b.error.contains("modulus"));
    // A bending profile must say how the beam is loaded.
    auto c = loadProfile(variant(dir, "iso-178-2019", [](QJsonObject &r) {
        QJsonObject in = r["inputs"].toObject();
        in["fixture"] = "five-point";
        r["inputs"] = in;
    }));
    MS_CHECK(!c.profile);
    MS_CHECK(c.error.contains("five-point"));
    // A validity check on a quantity MatterSense does not know.
    auto d = loadProfile(variant(dir, "iso-178-2019", [](QJsonObject &r) {
        QJsonArray v = r["validity"].toArray();
        QJsonObject x = v[0].toObject();
        x["numerator"] = "colour";
        v[0] = x;
        r["validity"] = v;
    }));
    MS_CHECK(!d.profile);
    MS_CHECK(d.error.contains("colour"));
}

int main() { return ms::test::run(); }

// results.csv in the CSV style chosen (exports-v1 section 3a, 2026-12-16):
// ms-analyze --csv follows --csv-separator and --csv-decimal as the curve
// CSV does; a record's results.csv keeps the default. The document is
// built here rather than analysed, so it can be lopsided: a value with a
// fraction, a reported value with one, and a reason holding both a comma
// and a semicolon, which only the chosen separator may quote.
static QJsonObject styleDoc()
{
    QJsonArray results;
    results.append(QJsonObject{{"id", "Agt"}, {"symbol", "A_gt"}, {"status", "determined"},
                               {"value", 0.3332635}, {"unit", "1"},
                               {"reported", QJsonObject{{"value", "33.5"}, {"unit", "%"}}}});
    results.append(QJsonObject{{"id", "ReH"}, {"symbol", "R_eH"}, {"status", "not-determined"},
                               {"value", QJsonValue()}, {"unit", "Pa"},
                               {"reason", "no yield point: none, as found; see the curve"}});
    return QJsonObject{{"conformity", QJsonObject{{"status", "aligned"}}}, {"results", results}};
}

MS_CASE(results_csv_with_semicolons_and_decimal_commas)
{
    const QString csv = resultsCsv(styleDoc(), CsvFormat{';', ','});
    MS_CHECK(csv == "id;symbol;status;value;unit;reported_value;reported_unit;u;k;conformity;reason\n"
                    "Agt;A_gt;determined;0,3332635;1;33,5;%;;;aligned;\n"
                    "ReH;R_eH;not-determined;;Pa;;;;;aligned;\"no yield point: none, as found; see the curve\"\n");
}

MS_CASE(results_csv_with_tabs_quotes_only_what_holds_a_tab)
{
    const QString csv = resultsCsv(styleDoc(), CsvFormat{'\t', '.'});
    MS_CHECK(csv == "id\tsymbol\tstatus\tvalue\tunit\treported_value\treported_unit\tu\tk\tconformity\treason\n"
                    "Agt\tA_gt\tdetermined\t0.3332635\t1\t33.5\t%\t\t\taligned\t\n"
                    "ReH\tR_eH\tnot-determined\t\tPa\t\t\t\t\taligned\tno yield point: none, as found; see the curve\n");
}

MS_CASE(results_csv_by_default_is_the_one_a_record_holds)
{
    // Comma between columns and a point for decimals, as results-v1
    // section 3 gives it; the reason holds a comma, so it is quoted.
    const QString csv = resultsCsv(styleDoc());
    MS_CHECK(csv == resultsCsv(styleDoc(), CsvFormat{}));
    MS_CHECK(csv.contains("\nAgt,A_gt,determined,0.3332635,1,33.5,%,,,aligned,\n"));
    MS_CHECK(csv.endsWith(",aligned,\"no yield point: none, as found; see the curve\"\n"));
}

MS_CASE(results_csv_in_a_refused_style_is_not_written)
{
    MS_CHECK(resultsCsv(styleDoc(), CsvFormat{',', ','}).isEmpty());
}
