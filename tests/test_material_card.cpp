// The material card (docs/specs/material-card-v1.md): typed by hand, taken
// from tests, written as FreeCAD's .FCMat and as a whole CalculiX material,
// and read back.
//
// Expected numbers are worked out by hand here or come from a named table,
// never from MatterSense's own code. fixtures/cards/copper-nickel.FCMat is
// written by hand, with models and a unit this program does not know.

#include "core/MaterialCard.h"
#include "core/Session.h"
#include "check.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include <QTemporaryDir>

using namespace ms::core;

namespace {

QString fixture(const char *rel) { return QString(MS_FIXTURES) + "/" + rel; }

QString contents(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

MaterialCard back(const MaterialCard &c)
{
    const CardOrError r = parseCard(writeCard(c).toUtf8());
    if (!r.card)
        std::printf("  %s\n", qPrintable(r.error));
    return r.card.value_or(MaterialCard{});
}

MaterialCard steel()
{
    MaterialCard c;
    setCardValue(c, "Name", "S355 \"as rolled\": plate");
    setCardValue(c, "YoungsModulus", "210", "GPa", {"handbook", "EN 1993-1-1"});
    setCardValue(c, "PoissonRatio", "0.3");
    setCardValue(c, "Density", "7.85", "g/cm^3", {"datasheet", ""});
    return c;
}

Session bend(const char *profile, const char *data, double b, double h, double L)
{
    Session s;
    s.profile = profile;
    s.openData(fixture(data));
    s.specimen.width = b;
    s.specimen.thickness = h;
    s.fixture.span = L;
    s.analyse();
    return s;
}

Session pull()
{
    Session s;
    s.profile = "iso-6892-1-2019";
    s.openData(fixture("synthetic/ro-continuous.csv"));
    s.specimen.shape = Specimen::Shape::GivenArea;
    s.specimen.area = 78.54e-6;
    s.specimen.gaugeLength = 50e-3;
    s.specimen.material = "RO test steel";
    s.analyse();
    return s;
}

} // namespace

MS_CASE(a_typed_card_reads_back_with_its_units_and_sources)
{
    MaterialCard c = steel();
    setCardValue(c, "ThermalExpansionCoefficient", "12", "µm/m/K");
    setCardValue(c, "Elongation", "22");
    const QString text = writeCard(c);
    MS_CHECK(text.startsWith("---\n"));
    MS_CHECK(text.contains("YoungsModulus: \"210 GPa\""));
    MS_CHECK(text.contains("Density: \"7.85 g/cm^3\""));
    MS_CHECK(text.contains("PoissonRatio: \"0.3\""));
    MS_CHECK(text.contains("Elongation: \"22\""));          // percent, FreeCAD's bare number
    MS_CHECK(text.contains("7b561d1d-fb9b-44f6-9da9-56a4f74d7536"));
    MS_CHECK(!text.contains("YieldStrength"));               // never given, never written
    const MaterialCard r = back(c);
    MS_CHECK(r.name() == "S355 \"as rolled\": plate");
    MS_CHECK(r.values.at("YoungsModulus").value == "210");
    MS_CHECK(r.values.at("YoungsModulus").unit == "GPa");
    MS_CHECK(r.values.at("YoungsModulus").source.kind == "handbook");
    MS_CHECK(r.values.at("YoungsModulus").source.text == "EN 1993-1-1");
    MS_CHECK(r.values.at("Density").source.kind == "datasheet");
    MS_CHECK(r.values.at("PoissonRatio").source.empty());
    MS_NEAR(r.si("YoungsModulus").value_or(0), 210e9, 1);
    MS_NEAR(r.si("Density").value_or(0), 7850, 1e-6);
    MS_NEAR(r.si("ThermalExpansionCoefficient").value_or(0), 12e-6, 1e-15);
    MS_NEAR(r.si("Elongation").value_or(0), 0.22, 1e-12);
    MS_CHECK(!r.uuid.isEmpty());
    MS_CHECK(back(r).uuid == r.uuid);                       // the same card stays the same card
}

// FreeCAD 1.1 has no millipascal ("syntax error"): found by tests/freecad.
MS_CASE(a_viscosity_in_mpas_is_written_in_a_unit_freecad_knows)
{
    MaterialCard c = steel();
    setCardValue(c, "DynamicViscosity", "1.0", "mPa*s");
    MS_CHECK(writeCard(c).contains("DynamicViscosity: \"1.0 g/m/s\""));
    MS_CHECK(back(c).values.at("DynamicViscosity").unit == "mPa*s");
    MS_NEAR(back(c).si("DynamicViscosity").value_or(0), 1e-3, 1e-15);
}

MS_CASE(values_freecad_has_no_field_for_come_back_from_the_comments)
{
    MaterialCard c = steel();
    MS_CHECK(setCardValue(c, "Damping", "0.02").isEmpty());
    MS_CHECK(setCardValue(c, "GlassTransition", "105", "°C", {"datasheet", "DSC: midpoint; 10 K/min"}).isEmpty());
    MS_CHECK(setCardValue(c, "FlexuralStrength", "174", "MPa").isEmpty());
    const MaterialCard r = back(c);
    MS_NEAR(r.si("Damping").value_or(0), 0.02, 1e-12);
    MS_NEAR(r.si("GlassTransition").value_or(0), 378.15, 1e-9);
    MS_NEAR(r.si("FlexuralStrength").value_or(0), 174e6, 1);
    MS_REQUIRE(r.values.count("GlassTransition"));
    MS_CHECK(r.values.at("GlassTransition").source.text == "DSC: midpoint; 10 K/min");
}

MS_CASE(a_line_break_in_a_source_cannot_break_the_file)
{
    MaterialCard c = steel();
    setCardValue(c, "PoissonRatio", "0.3", {}, {"note", "one\ntwo:\n  three"});
    setCardValue(c, "Description", "line 1\nline \"2\"\\ # not a comment");
    const MaterialCard r = back(c);
    MS_REQUIRE(r.values.count("PoissonRatio") && r.values.count("Description"));
    MS_CHECK(r.values.at("PoissonRatio").source.text == "one two: three");
    MS_CHECK(r.values.at("Description").value == "line 1\nline \"2\"\\ # not a comment");
}

MS_CASE(a_value_that_cannot_be_is_refused_and_changes_nothing)
{
    MaterialCard c = steel();
    MS_CHECK(setCardValue(c, "PoissonRatio", "0.5").contains("0.5"));
    MS_CHECK(!setCardValue(c, "Density", "-1", "kg/m^3").isEmpty());
    MS_CHECK(!setCardValue(c, "YoungsModulus", "2x", "GPa").isEmpty());
    MS_CHECK(!setCardValue(c, "YoungsModulus", "nan", "GPa").isEmpty());
    MS_CHECK(!setCardValue(c, "ThermalExpansionReferenceTemperature", "-300", "°C").isEmpty());
    MS_NEAR(c.si("PoissonRatio").value_or(0), 0.3, 1e-12);
    MS_NEAR(c.si("Density").value_or(0), 7850, 1e-6);
    MS_CHECK(setCardValue(c, "PoissonRatio", "0,29").isEmpty());  // a decimal comma
    MS_NEAR(c.si("PoissonRatio").value_or(0), 0.29, 1e-12);
    MS_CHECK(setCardValue(c, "PoissonRatio", "").isEmpty());      // emptied
    MS_CHECK(!writeCard(c).contains("PoissonRatio"));
}

MS_CASE(a_card_from_elsewhere_keeps_what_is_not_known_here)
{
    const CardOrError r = readCard(fixture("cards/copper-nickel.FCMat"));
    MS_REQUIRE(r.card.has_value());
    MaterialCard c = *r.card;
    MS_NEAR(c.si("YoungsModulus").value_or(0), 122e9, 1);
    MS_NEAR(c.si("ThermalExpansionCoefficient").value_or(0), 17.1e-6, 1e-15);
    MS_CHECK(c.elastic.size() == 2);
    // A unit nobody here can read: shown as it stands, no number made of it.
    MS_CHECK(c.values.at("YieldStrength").value == "148 newtons");
    MS_CHECK(!c.si("YieldStrength"));
    setCardValue(c, "Density", "8900", "kg/m^3");
    setCardValue(c, "ElectricalConductivity", "5.22", "MS/m");
    const QString out = writeCard(c);
    for (const char *kept : {"# A card from somewhere else", "0c9d5c9e-5d0f-4c57-9a55-6f8b3a1c7e21",
                             "C70600", "Annealed 677 °C", "62839fb0-d854-4b44-92df-b7249213de49",
                             "148 newtons", "SomebodysOwnModel", "CC0-1.0", "A colleague",
                             "DiffuseColor: \"(0.8, 0.5, 0.4, 1.0)\"", "76 K", "134 GPa"})
        if (!out.contains(kept)) {
            std::printf("  lost: %s\n", kept);
            MS_CHECK(false);
        }
    // Density stood in two models: both changed.
    MS_CHECK(out.count("Density: \"8900 kg/m^3\"") == 2);
    MS_CHECK(out.contains("ElectricalConductivity: \"5.22 MS/m\""));
    const CardOrError again = parseCard(out.toUtf8());
    MS_REQUIRE(again.card.has_value());
    // The file read back once more is the same file.
    MS_CHECK(writeCard(*again.card) == out);
}

MS_CASE(a_file_that_is_no_card_is_refused_in_words)
{
    MS_CHECK(!parseCard("force,extension\n1,2\n").error.isEmpty());
    MS_CHECK(!parseCard("a: [1, 2\nb: {").error.isEmpty());
    MS_CHECK(!parseCard("").error.isEmpty());
    MS_CHECK(readCard("/nowhere/at/all.FCMat").error.contains("all.FCMat"));
}

MS_CASE(a_plastic_curve_is_read_from_a_table_or_a_plastic_block)
{
    const Hardening t = parsePlastic("# stress strain\nstress; strain\n355; 0\n400;0,02\n510;0,15\n");
    MS_CHECK(t.error.isEmpty());
    MS_REQUIRE(t.points.size() == 3);
    MS_NEAR(t.points[1].trueStress, 400e6, 1);
    MS_NEAR(t.points[1].plasticStrain, 0.02, 1e-12);
    MS_CHECK(parsePlastic("355 0\n400 0.02").points.size() == 2);
    MS_CHECK(parsePlastic("355, 0\n400, 0.02").points.size() == 2);
    const Hardening b = parsePlastic("** from a test\n*PLASTIC\n355, 0\n400, 0.02\n");
    MS_CHECK(b.points.size() == 2);
    MS_CHECK(b.notes == QStringList{"from a test"});
    MS_CHECK(!parsePlastic("355 0.01\n400 0.02").error.isEmpty());   // must start at zero
    MS_CHECK(!parsePlastic("355 0\n400 0.02\n410 0.01").error.isEmpty());
    MS_CHECK(!parsePlastic("355 0\n300 0.02").error.isEmpty());      // may not fall
    MS_CHECK(!parsePlastic("355 0\n400 hello").error.isEmpty());
    MS_CHECK(!parsePlastic("").error.isEmpty());
}

MS_CASE(stiffness_by_temperature_is_read_from_typed_rows)
{
    const ElasticRows r = parseElastic("temperature\tstiffness\n500\t150\n20\t210\t0,3\n");
    MS_CHECK(r.error.isEmpty());
    MS_REQUIRE(r.rows.size() == 2);
    MS_NEAR(r.rows[0].kelvin, 293.15, 1e-9);     // sorted
    MS_NEAR(r.rows[0].youngsModulus, 210e9, 1);
    MS_NEAR(r.rows[0].poissonRatio.value_or(0), 0.3, 1e-12);
    MS_CHECK(!r.rows[1].poissonRatio);
    MS_CHECK(parseElastic("20 210").rows.size() == 1);
    MS_CHECK(parseElastic("").error.isEmpty());
    MS_CHECK(!parseElastic("20 210\n20 200").error.isEmpty());
    MS_CHECK(!parseElastic("20 -1").error.isEmpty());
    MS_CHECK(!parseElastic("20 210 0.6").error.isEmpty());
}

MS_CASE(the_calculix_material_is_whole_and_in_mm_n_s)
{
    MaterialCard c = steel();
    QString err;
    setCardValue(c, "ThermalConductivity", "50", "W/m/K");
    setCardValue(c, "SpecificHeat", "0.46", "kJ/kg/K");
    setCardValue(c, "ThermalExpansionCoefficient", "12", "µm/m/K");
    setCardValue(c, "ThermalExpansionReferenceTemperature", "20", "°C");
    c.plastic = parsePlastic("355 0\n510 0.15");
    const QString inp = calculixMaterial(c, &err);
    MS_CHECK(err.isEmpty());
    MS_CHECK(inp.contains("mm, N, s"));
    MS_CHECK(inp.contains("*MATERIAL, NAME=S355_as_rolled_plate\n"));
    MS_CHECK(inp.contains("*ELASTIC\n210000, 0.3\n"));
    MS_CHECK(inp.contains("*DENSITY\n7.85e-09\n"));
    MS_CHECK(inp.contains("*EXPANSION, ZERO=293.15\n1.2e-05\n"));
    MS_CHECK(inp.contains("*CONDUCTIVITY\n50\n"));       // W/(m K) is N/(s K)
    MS_CHECK(inp.contains("*SPECIFIC HEAT\n4.6e+08\n"));  // 460 J/(kg K) in mm2/(s2 K)
    MS_CHECK(inp.contains("*PLASTIC\n355, 0\n510, 0.15\n"));
    setCardValue(c, "PoissonRatio", "");
    MS_CHECK(calculixMaterial(c, &err).isEmpty());
    MS_CHECK(err.contains("Poisson"));
}

MS_CASE(stiffness_by_temperature_and_by_direction_reach_calculix)
{
    MaterialCard c = steel();
    c.elastic = {{293.15, 210e9, 0.3}, {773.15, 150e9, std::nullopt}};
    QString err;
    MS_CHECK(calculixMaterial(c, &err).contains("*ELASTIC\n210000, 0.3, 293.15\n150000, 0.3, 773.15\n"));
    MS_CHECK(back(c).elastic.size() == 2);
    MS_NEAR(back(c).elastic.back().youngsModulus, 150e9, 1);

    MaterialCard w;
    setCardValue(w, "Name", "Spruce");
    const char *v[][3] = {{"YoungsModulusX", "11", "GPa"}, {"YoungsModulusY", "0.7", "GPa"},
                          {"YoungsModulusZ", "0.4", "GPa"}, {"PoissonRatioXY", "0.4", ""},
                          {"PoissonRatioXZ", "0.45", ""}, {"PoissonRatioYZ", "0.5", ""},
                          {"ShearModulusXY", "600", "MPa"}, {"ShearModulusXZ", "650", "MPa"},
                          {"ShearModulusYZ", "40", "MPa"}};
    for (const auto &p : v)
        MS_CHECK(setCardValue(w, p[0], p[1], p[2]).isEmpty());
    MS_CHECK(calculixMaterial(w, &err).contains(
        "*ELASTIC, TYPE=ENGINEERING CONSTANTS\n11000, 700, 400, 0.4, 0.45, 0.5, 600, 650,\n40\n"));
}

MS_CASE(one_line_says_what_the_card_is_ready_for)
{
    MaterialCard c;
    MS_CHECK(cardReadiness(c).contains("Strength needs stiffness and Poisson's ratio"));
    c = steel();
    MS_CHECK(cardReadiness(c).startsWith("Ready for strength and vibration."));
    MS_CHECK(cardReadiness(c).contains("Heat needs conductivity."));
    setCardValue(c, "ThermalConductivity", "50", "W/m/K");
    MS_CHECK(cardReadiness(c).contains("heat"));
    MS_CHECK(!cardReadiness(c).contains("needs"));
}

MS_CASE(values_that_contradict_each_other_are_said)
{
    MaterialCard c = steel();
    MS_CHECK(cardDoubts(c).isEmpty());
    setCardValue(c, "ShearModulus", "80.8", "GPa");   // 210 / 2.6 = 80.77
    MS_CHECK(cardDoubts(c).isEmpty());
    setCardValue(c, "ShearModulus", "70", "GPa");
    MS_CHECK(cardDoubts(c).join(' ').contains("Shear modulus"));
    setCardValue(c, "ShearModulus", "");
    setCardValue(c, "YieldStrength", "500", "MPa");
    setCardValue(c, "UltimateTensileStrength", "400", "MPa");
    MS_CHECK(cardDoubts(c).size() == 1);
}

MS_CASE(a_pull_gives_stiffness_yield_strength_and_the_curve_with_their_source)
{
    const Session s = pull();
    MS_REQUIRE(s.analysis().has_value());
    const TakenFromTest t = takeFromTest(*s.analysis(), s.specimen, s.fixture, std::nullopt);
    MaterialCard c;
    putOnCard(c, t);
    const QString card = writeCard(c);
    MS_CHECK(card.contains("Name: \"RO test steel\""));
    MS_CHECK(card.contains("YoungsModulus: \"199.9 GPa\""));  // as reported
    MS_CHECK(card.contains("YieldStrength: \"300 MPa\""));
    MS_CHECK(card.contains("UltimateTensileStrength: \"500 MPa\""));
    MS_CHECK(!card.contains("PoissonRatio:") && !card.contains("Density:"));
    MS_CHECK(c.values.at("YieldStrength").source.kind == "measured");
    for (const char *w : {"Rp0.2", "ISO 6892-1:2019", "aligned", "ro-continuous.csv"})
        MS_CHECK(c.values.at("YieldStrength").source.text.contains(w));
    MS_CHECK(c.plastic.points.size() == 20);
}

MS_CASE(taking_from_a_test_says_what_it_would_replace_and_can_leave_it)
{
    const Session s = pull();
    const TakenFromTest t = takeFromTest(*s.analysis(), s.specimen, s.fixture, std::nullopt);
    MaterialCard c = steel();
    MS_CHECK(wouldReplace(c, t) == QStringList{"YoungsModulus"});   // the name is not replaced
    putOnCard(c, t, {"YoungsModulus"});
    MS_CHECK(c.values.at("YoungsModulus").value == "210");
    MS_CHECK(c.values.at("UltimateTensileStrength").value == "500");
    MS_CHECK(c.name().startsWith("S355"));
}

MS_CASE(bending_gives_stiffness_corrected_for_shear_and_a_bending_strength)
{
    const Session s = bend("iso-178-2019", "modes/beam-3pt.csv", 10.2e-3, 4.1e-3, 64e-3);
    MS_REQUIRE(s.analysis().has_value());
    // By hand: r = 2.4 * 1.35 * (4.1/64)^2 = 0.0132970; 2800 MPa * 1.013297 = 2837.2 MPa.
    const TakenFromTest with = takeFromTest(*s.analysis(), s.specimen, s.fixture, 0.35);
    MaterialCard c;
    putOnCard(c, with);
    MS_NEAR(c.si("YoungsModulus").value_or(0), 2837.2e6, 1.0e6);
    MS_CHECK(c.values.at("YoungsModulus").source.text.contains("corrected for shear"));
    const TakenFromTest without = takeFromTest(*s.analysis(), s.specimen, s.fixture, std::nullopt);
    MS_CHECK(without.values.at("YoungsModulus").source.text.contains("no Poisson's ratio"));
    MaterialCard d;
    putOnCard(d, without);
    MS_NEAR(d.si("YoungsModulus").value_or(0), 2800e6, 1.0e6);
    MS_NEAR(d.si("FlexuralStrength").value_or(0), 92e6, 0.1e6);
    MS_CHECK(!d.values.count("UltimateTensileStrength"));     // never tensile
    MS_CHECK(d.plastic.points.empty());
}

MS_CASE(a_bent_laminate_is_not_corrected_and_says_layup_and_direction)
{
    Session s = bend("iso-14125-1998-four-point", "modes/beam-4pt.csv", 15.3e-3, 2.7e-3, 81e-3);
    s.fixture.loadingSpan = 27e-3;
    s.fixture.deflectionAt = Fixture::DeflectionAt::LoadingPoints;
    s.analyse();
    MS_REQUIRE(s.analysis().has_value());
    const TakenFromTest t = takeFromTest(*s.analysis(), s.specimen, s.fixture, 0.3);
    MaterialCard c;
    putOnCard(c, t);
    MS_NEAR(c.si("YoungsModulus").value_or(0), 25e9, 0.01e9);
    MS_CHECK(c.values.at("YoungsModulus").source.text.contains("layup"));
    MS_CHECK(!c.values.at("YoungsModulus").source.text.contains("corrected for shear"));
}

MS_CASE(a_saved_card_has_its_files_beside_it_and_opens_whole)
{
    QTemporaryDir dir;
    MaterialCard c = steel();
    c.plastic = parsePlastic("** typed\n*PLASTIC\n355, 0\n510, 0.15");
    c.plasticSource = {"handbook", "table 4"};
    CardFiles f = saveCard(c, dir.filePath("s355"));
    MS_CHECK(f.error.isEmpty());
    MS_CHECK(f.written.size() == 4);
    MS_CHECK(QDir(dir.path()).entryList(QDir::Files)
             == QStringList({"s355-material.inp", "s355-plastic.inp", "s355-yieldpoints.txt", "s355.FCMat"}));
    MS_CHECK(contents(dir.filePath("s355-yieldpoints.txt")).startsWith("355, 0\n"));
    const CardOrError r = readCard(dir.filePath("s355.FCMat"));
    MS_REQUIRE(r.card.has_value());
    MS_REQUIRE(r.card->plastic.points.size() == 2);
    MS_NEAR(r.card->plastic.points[1].trueStress, 510e6, 1);
    MS_CHECK(r.card->plasticSource.text == "table 4");
    // Without a curve any more, no old curve is left to be read as this card's.
    MaterialCard n = *r.card;
    n.plastic = {};
    f = saveCard(n, dir.filePath("s355"));
    MS_CHECK(!QFile::exists(dir.filePath("s355-plastic.inp")));
    MS_CHECK(!QFile::exists(dir.filePath("s355-yieldpoints.txt")));
}

MS_CASE(density_by_weighing_in_air_and_water)
{
    // Published values, CIPM 2001: 999.975 at 4 C, 998.207 at 20 C, 997.047 at 25 C.
    MS_NEAR(waterDensity(4), 999.975, 0.001);
    MS_NEAR(waterDensity(20), 998.207, 0.001);
    MS_NEAR(waterDensity(25), 997.047, 0.001);
    // 78.5 g in air, 68.5 g in water at 20 C: 7.85 times the water's density.
    MS_NEAR(densityByWeighing(0.0785, 0.0685, 20).value_or(0), 7835.9, 0.1);
    MS_CHECK(!densityByWeighing(0.01, 0.01, 20));
    MS_CHECK(!densityByWeighing(0.01, -0.001, 20).has_value());   // it floats: a sinker is needed
    MS_CHECK(!densityByWeighing(0.0785, 0.0685, 70));
}

// For tests/freecad: with MS_CARD_OUT=<folder>, cards that together hold
// every property in every unit offered, each beside its values in SI. The
// numbers are this program's; that FreeCAD reads the same is checked there.
MS_CASE(every_unit_offered_reads_back_the_same)
{
    const QString out = qEnvironmentVariable("MS_CARD_OUT");
    for (int k = 0; k < 6; ++k) {
        MaterialCard c;
        QJsonObject si;
        for (const CardProperty &p : cardProperties()) {
            const QString unit = p.units.empty() ? QString() : p.units[std::size_t(k) % p.units.size()].name;
            const QString value = p.text ? "words" : p.key.startsWith("PoissonRatio") ? "0.25" : p.key == "Damping" ? "0.5" : "20.5";
            const QString why = setCardValue(c, p.key, value, unit, {"datasheet", "a test of units"});
            if (!why.isEmpty())
                std::printf("  %s\n", qPrintable(why));
            MS_CHECK(why.isEmpty());
            if (!p.text && !p.model.isEmpty())
                si[p.key] = *c.si(p.key);
        }
        c.values["Name"].value = QString("Units %1").arg(k);
        c.elastic = {{293.15, 210e9, 0.3}, {773.15, 150e9, 0.31}};
        const MaterialCard r = back(c);
        for (const CardProperty &p : cardProperties())
            if (!p.text) {
                const double a = c.si(p.key).value_or(-1), b = r.si(p.key).value_or(-2);
                if (std::fabs(a - b) > 1e-7 * std::fabs(a)) {
                    std::printf("  %s: %g, %g\n", qPrintable(p.key), a, b);
                    MS_CHECK(false);
                }
            }
        if (!out.isEmpty()) {
            QFile f(out + QString("/units-%1.json").arg(k));
            MS_REQUIRE(f.open(QIODevice::WriteOnly));
            f.write(QJsonDocument(si).toJson());
            MS_CHECK(saveCard(c, out + QString("/units-%1").arg(k)).error.isEmpty());
        }
    }
    if (!out.isEmpty()) {
        MaterialCard c = steel();
        c.plastic = parsePlastic("355 0\n510 0.15");
        MS_CHECK(saveCard(c, out + "/typed").error.isEmpty());
    }
}

int main() { return ms::test::run(); }
