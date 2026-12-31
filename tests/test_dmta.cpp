// DMTA: real instrument exports read (fixtures/dmta/SOURCE.md), and the
// glass transition found.
//
// Expected numbers are the data's own (its readme, its rows) or those of a
// curve made here from a formula with a known answer.

#include "core/Dmta.h"
#include "check.h"

#include <QFile>

#include <cmath>

using namespace ms::core;

namespace {

QString fixture(const char *name) { return QString(MS_FIXTURES) + "/dmta/" + name; }

Dmta read(const QStringList &paths, const DmtaUnits &u = {})
{
    const DmtaOrError r = readDmta(paths, u);
    if (!r.dmta)
        std::printf("  %s\n", qPrintable(r.error));
    return r.dmta.value_or(Dmta{});
}

// E' falls from 3 GPa to 30 MPa as a logistic about `at`, whose steepest
// point is `at` exactly; the loss modulus peaks there too.
std::vector<ms::analysis::DynamicPoint> logistic(double at, double from, double to, double step)
{
    std::vector<ms::analysis::DynamicPoint> p;
    for (double t = from; t <= to; t += step) {
        const double x = 1 / (1 + std::exp((t - at) / 5));
        p.push_back({t, 30e6 + 2.97e9 * x, 20e6 + 800e6 * x * (1 - x)});
    }
    return p;
}

} // namespace

MS_CASE(the_peaks_are_where_the_datas_own_readme_says)
{
    const Dmta d = read({fixture("dtu-epoxy-1Hz.txt")});
    MS_REQUIRE(d.samples.size() == 1);
    MS_CHECK(d.samples[0].points.size() == 477);
    MS_CHECK(!d.samples[0].shear);
    const auto f = dmtaUsualFrequency(d.samples[0]);
    MS_REQUIRE(f.has_value());
    MS_NEAR(*f, 1.0, 0.001);
    const DmtaResult r = analyseDmta(d.samples[0], f);
    MS_REQUIRE(r.transition.lossPeak.temperature && r.transition.tanDeltaPeak.temperature);
    MS_NEAR(*r.transition.lossPeak.temperature, 71.4, 0.6);
    MS_NEAR(*r.transition.tanDeltaPeak.temperature, 77.4, 0.6);
    MS_REQUIRE(r.transition.inflection.temperature && r.transition.onset.temperature);
    // The order the four readings always come in.
    MS_CHECK(*r.transition.onset.temperature < *r.transition.inflection.temperature);
    MS_CHECK(*r.transition.inflection.temperature < *r.transition.tanDeltaPeak.temperature);
}

MS_CASE(a_made_curve_gives_its_exact_inflection_and_onset)
{
    const auto g = ms::analysis::glassTransition(ms::analysis::dynamicCurve(logistic(100, 20, 160, 0.5)));
    MS_REQUIRE(g.inflection.temperature && g.lossPeak.temperature && g.onset.temperature);
    MS_NEAR(*g.inflection.temperature, 100, 0.6);
    MS_NEAR(*g.lossPeak.temperature, 100, 0.3);
    // The steepest tangent (slope -2.97 GPa / (4 * 5 C)) meets the plateau
    // 2 * 5 C before the middle.
    MS_NEAR(*g.onset.temperature, 90, 1.0);
}

// The transition is the storage modulus's own: not where the loss modulus
// peaks, 6 C later here.
MS_CASE(the_inflection_is_the_storage_modulus_own)
{
    auto p = logistic(100, 20, 160, 0.5);
    for (auto &q : p) {
        const double x = 1 / (1 + std::exp((q.temperature - 106) / 5));
        q.loss = 20e6 + 800e6 * x * (1 - x);
    }
    const auto g = ms::analysis::glassTransition(ms::analysis::dynamicCurve(p));
    MS_REQUIRE(g.inflection.temperature && g.lossPeak.temperature);
    MS_NEAR(*g.inflection.temperature, 100, 0.6);
    MS_NEAR(*g.lossPeak.temperature, 106, 0.3);
}

MS_CASE(one_file_for_each_temperature_makes_one_test)
{
    const Dmta d = read({fixture("dtu-epoxy-sweep-T020.txt"), fixture("dtu-epoxy-sweep-T100.txt"), fixture("dtu-epoxy-sweep-T070.txt")});
    MS_REQUIRE(d.samples.size() == 1 && d.files.size() == 3);
    MS_CHECK(d.samples[0].points.size() == 180);
    MS_CHECK(dmtaFrequencies(d.samples[0]).size() == 60);
    const DmtaResult r = analyseDmta(d.samples[0], 1.0);
    MS_CHECK(r.curve.points.size() == 3);
    MS_CHECK(!r.transition.inflection.temperature);
    MS_CHECK(!r.transition.inflection.why.empty());
}

MS_CASE(radians_per_second_become_hertz)
{
    const Dmta d = read({fixture("trios-p3ht.txt")});
    MS_REQUIRE(d.samples.size() == 1);
    MS_NEAR(*d.samples[0].points[0].frequency, 1.0, 1e-5);
    MS_NEAR(d.samples[0].points[0].temperature, -9.95, 1e-9);
    MS_NEAR(d.samples[0].points[0].storage, 564.703e6, 1);
    MS_NEAR(d.samples[0].points[0].loss, 45.5685e6, 1);
}

MS_CASE(the_signals_of_a_ta_text_file_are_its_columns)
{
    const Dmta d = read({fixture("q800-multifrequency.txt")});
    MS_REQUIRE(d.samples.size() == 1);
    MS_CHECK(dmtaFrequencies(d.samples[0]).size() == 16);
    MS_NEAR(d.samples[0].points[0].temperature, 15.49963, 1e-9);
    MS_NEAR(d.samples[0].points[0].storage, 339.865e6, 1);
    MS_NEAR(*d.samples[0].points[0].frequency, 39.8, 1e-9);
}

MS_CASE(kelvin_becomes_celsius)
{
    const Dmta d = read({fixture("pa66-master.csv")});
    MS_REQUIRE(d.samples.size() == 1);
    MS_NEAR(d.samples[0].points[0].temperature, 34.85, 1e-9);
    MS_NEAR(d.samples[0].points[0].loss, 97.4769887593794e6, 1);
}

MS_CASE(samples_side_by_side_are_kept_apart_with_their_names)
{
    const Dmta d = read({fixture("pla-side-by-side.txt")});
    MS_REQUIRE(d.samples.size() == 3);
    MS_CHECK(d.samples[0].name == "PLA at 60Cdeg" && d.samples[1].name == "PLA at 90Cdeg" && d.samples[2].name == "PLA at 115Cdeg");
    MS_NEAR(d.samples[1].points[0].storage, 1.68e9, 1);
    MS_NEAR(d.samples[2].points[0].temperature, 29.2, 1e-9);
    // No loss modulus in the file: tan delta times the storage modulus.
    MS_NEAR(d.samples[2].points[0].loss, 0.0248 * 1.74e9, 1);
    MS_CHECK(!d.samples[0].points[0].frequency);
    MS_CHECK(d.notes.join(' ').contains("frequency"));
}

MS_CASE(columns_named_only_by_their_units_are_read)
{
    const Dmta d = read({fixture("tpu-units-only.csv")});
    MS_REQUIRE(d.samples.size() == 4);
    MS_CHECK(d.samples[0].name == "AW" && d.samples[3].name == "AT20");
    MS_NEAR(d.samples[3].points[0].storage, 3201.2e6, 1);
    MS_NEAR(d.samples[3].points[0].loss, 99.687e6, 1);
}

MS_CASE(units_the_file_does_not_give_are_asked_for_never_guessed)
{
    const DmtaOrError r = readDmta({fixture("pla-no-units.txt")});
    MS_CHECK(!r.dmta);
    MS_CHECK(r.unitsNeeded == QStringList({"temperature", "modulus"}));
    const Dmta d = read({fixture("pla-no-units.txt")}, {"C", "MPa"});
    MS_REQUIRE(d.samples.size() == 1);
    MS_NEAR(d.samples[0].points[0].storage, 2508.535e6, 1);
}

MS_CASE(a_melted_samples_noise_is_no_peak_and_the_range_is_the_users)
{
    const Dmta d = read({fixture("tpu-units-only.csv")});
    MS_REQUIRE(d.samples.size() == 4);
    const DmtaResult whole = analyseDmta(d.samples[1], std::nullopt);  // tan delta 22000 before the cut
    MS_CHECK(whole.curve.molten > 0 && whole.transition.tanDeltaHeight < 10);
    // The soft segments' transition, below room temperature.
    const DmtaResult cold = analyseDmta(d.samples[1], std::nullopt, std::pair{-50.0, 50.0});
    MS_REQUIRE(cold.transition.inflection.temperature.has_value());
    MS_CHECK(*cold.transition.inflection.temperature > -50 && *cold.transition.inflection.temperature < 50);
    MS_CHECK(cold.notes.join(' ').contains("as chosen"));
}

MS_CASE(a_frequency_without_a_unit_is_asked_about)
{
    const QByteArray f = "Sample Temperature (C),Program Temperature (C),Frequency,Storage Modulus (Pa),Tan Delta,\n"
                         "20.1,20,6.2831853,1000000000,0.02,\n21.2,21,6.2831853,1000000000,0.02,\n";
    MS_CHECK(parseDmta(f).unitsNeeded == QStringList("frequency"));
    const DmtaOrError r = parseDmta(f, {{}, {}, "rad/s"});
    MS_REQUIRE(r.dmta.has_value());
    MS_NEAR(*r.dmta->samples[0].points[0].frequency, 1.0, 1e-6);
    MS_NEAR(r.dmta->samples[0].points[0].temperature, 20.1, 1e-9);
}

MS_CASE(a_decimal_comma_is_read)
{
    const DmtaOrError r = parseDmta("Temperature (C);Frequency (Hz);E' (MPa);E'' (MPa)\n20,5;1;3000,5;60,25\n21,5;1;2999;61\n");
    MS_REQUIRE(r.dmta.has_value());
    MS_NEAR(r.dmta->samples[0].points[0].storage, 3000.5e6, 1);
    MS_NEAR(r.dmta->samples[0].points[0].loss, 60.25e6, 1);
}

MS_CASE(a_tensile_export_is_not_taken_for_dmta)
{
    QFile f(QString(MS_FIXTURES) + "/bam-s355/Zx2.csv");
    MS_REQUIRE(f.open(QIODevice::ReadOnly));
    MS_CHECK(!looksLikeDmta(f.readAll()));
    QFile g(fixture("trios-p3ht.txt"));
    MS_REQUIRE(g.open(QIODevice::ReadOnly));
    MS_CHECK(looksLikeDmta(g.readAll()));
}

MS_CASE(a_run_that_heats_and_cools_keeps_its_longest_stretch)
{
    auto p = logistic(80, 0, 120, 1);
    for (double t = 119; t > 60; t -= 1)
        p.push_back({t, 5e6, 1e6});
    const auto c = ms::analysis::dynamicCurve(p);
    MS_CHECK(c.turned);
    MS_CHECK(c.points.size() == 121);
}

MS_CASE(no_transition_measured_is_said_not_invented)
{
    const auto g = ms::analysis::glassTransition(ms::analysis::dynamicCurve(logistic(200, 20, 120, 1)));
    MS_CHECK(!g.inflection.temperature && !g.onset.temperature && !g.lossPeak.temperature && !g.tanDeltaPeak.temperature);
    MS_CHECK(!g.inflection.why.empty() && !g.onset.why.empty());
}

MS_CASE(the_card_gets_stiffness_by_temperature_damping_and_the_transition)
{
    const Dmta d = read({fixture("dtu-epoxy-1Hz.txt")});
    MS_REQUIRE(d.samples.size() == 1);
    const DmtaResult r = analyseDmta(d.samples[0], dmtaUsualFrequency(d.samples[0]));
    const TakenFromTest t = takeFromDmta(d, d.samples[0], r, 23, std::nullopt);
    MS_REQUIRE(t.values.count("YoungsModulus") && t.values.count("Damping") && t.values.count("GlassTransition"));
    // The row of the file nearest 23 C, read by eye: see the check below.
    double nearest = 1e9, e = 0, loss = 0;
    for (const DmtaPoint &p : d.samples[0].points)
        if (std::abs(p.temperature - 23) < nearest) {
            nearest = std::abs(p.temperature - 23);
            e = p.storage;
            loss = p.loss;
        }
    MS_NEAR(t.values.at("YoungsModulus").value.toDouble(), e * 1e-6, 0.005 * e * 1e-6);
    MS_NEAR(t.values.at("Damping").value.toDouble(), loss / e / 2, 0.05 * loss / e / 2);
    MS_CHECK(t.values.at("YoungsModulus").source.text.contains("1 Hz") && t.values.at("YoungsModulus").source.text.contains("23"));
    // -18.7 to 125.5 C: from -10 to 120, closer where it falls.
    MS_REQUIRE(t.elastic.size() > 14);
    MS_NEAR(t.elastic.front().kelvin, 263.15, 1e-9);
    MS_NEAR(t.elastic.back().kelvin, 393.15, 1e-9);

    // Straight lines between the values stay by the measurement, through
    // the hundredfold fall too.
    double worst = 0;
    for (const DmtaPoint &p : d.samples[0].points)
        for (std::size_t i = 1; i < t.elastic.size(); ++i) {
            const auto &a = t.elastic[i - 1], &b = t.elastic[i];
            const double k = p.temperature + 273.15;
            if (k >= a.kelvin && k <= b.kelvin)
                worst = std::max(worst, std::abs((a.youngsModulus + (b.youngsModulus - a.youngsModulus) * (k - a.kelvin) / (b.kelvin - a.kelvin)) / p.storage - 1));
        }
    MS_NEAR(worst, 0, 0.10);  // 0.085: a third of a degree, where it halves in 3 C

    MaterialCard c;
    setCardValue(c, "Name", "Epoxy");
    setCardValue(c, "PoissonRatio", "0.35");
    putOnCard(c, t);
    MS_CHECK(c.elastic.size() == t.elastic.size());
    MS_CHECK(c.name() == "Epoxy");
    QString why;
    MS_CHECK(calculixMaterial(c, &why).contains("393.15"));
    const CardOrError back = parseCard(writeCard(c).toUtf8());
    MS_REQUIRE(back.card.has_value());
    MS_CHECK(back.card->elastic.size() == t.elastic.size() && back.card->elasticSource.kind == "measured");

    // Another test's curve would replace it, and is asked about.
    TakenFromTest other = t;
    other.elastic[3].youngsModulus *= 1.1;
    MS_CHECK(wouldReplace(c, other) == QStringList("ElasticProperties"));
    putOnCard(c, other, {"ElasticProperties"});
    MS_NEAR(c.elastic[3].youngsModulus, t.elastic[3].youngsModulus, 1);
}

MS_CASE(a_shear_test_gives_stiffness_only_with_poissons_ratio)
{
    QByteArray f = "Temperature (C),Storage Modulus G' (MPa),Loss Modulus G\" (MPa)\n";
    for (int t = 0; t <= 40; ++t)
        f += QByteArray::number(t) + ",1000,20\n";
    const DmtaOrError r = parseDmta(f);
    MS_REQUIRE(r.dmta.has_value());
    const DmtaSample &s = r.dmta->samples[0];
    MS_REQUIRE(s.shear);
    const DmtaResult a = analyseDmta(s, std::nullopt);
    TakenFromTest t = takeFromDmta(*r.dmta, s, a, 23, std::nullopt);
    MS_CHECK(t.values.count("ShearModulus") && !t.values.count("YoungsModulus") && t.elastic.empty());
    t = takeFromDmta(*r.dmta, s, a, 23, 0.25);
    MS_REQUIRE(t.values.count("YoungsModulus"));
    MS_NEAR(t.values.at("YoungsModulus").value.toDouble(), 2500, 1);  // 2 * 1.25 * 1000
    MS_CHECK(t.elastic.size() == 5);
}

int main() { return ms::test::run(); }
