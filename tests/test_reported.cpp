// A second opinion: reported values beside MatterSense's, and what would
// explain a difference (ROADMAP, release 0.6).
//
// The reported numbers are BAM's own (tests/fixtures/bam-s355/reported.json)
// or worked out by hand from the synthetic curve's stated properties
// (E = 200 GPa, Rp0.2 = 300 MPa, S0 = 78.54 mm2); none comes from the code
// under test.
//
// NEGATIVE CHECKS, 2027-01-01, Reported.cpp broken one way at a time, each red:
// stiffness windows counted from the recorded zero (BAM's extensometer starts
// at -0.07 %: this case found that defect); a cross-section named from one
// strength; the zero point not tried; the difference the wrong way round;
// rounding ignored; a results table of several rows accepted (not caught at
// first: MTS's names match nothing anyway, so the case with "Mean" was added).
// NOT caught by any case: which of two stiffness windows that both give the
// value is the one named.

#include "core/Report.h"
#include "core/Reported.h"
#include "core/Session.h"
#include "check.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QTemporaryDir>

#include <cmath>
#include <cstdio>

using namespace ms::core;

namespace {

QString fixture(const char *rel) { return QString(MS_FIXTURES) + "/" + rel; }

// BAM's strip Zx2: E 199 GPa, ReH 379 MPa, Rm 504 MPa, Fm 60.70366 kN.
Session bam(double areaMm2 = 120.443771)
{
    Session s;
    s.profile = "iso-6892-1-2019";
    s.openData(fixture("bam-s355/Zx2.csv"));
    s.specimen.shape = Specimen::Shape::GivenArea;
    s.specimen.area = areaMm2 * 1e-6;
    s.specimen.gaugeLength = 50e-3;
    return s;
}

QJsonObject compared(Session &s, const char *id)
{
    if (!s.analyse())
        return {};
    return reportedFor(s.analysis()->doc, id);
}

bool hasCause(const QJsonObject &c, const char *code)
{
    for (const QJsonValue &v : c.value("causes").toArray())
        if (v.toObject().value("code").toString() == code)
            return true;
    return false;
}

QString causes(const QJsonObject &c)
{
    QString all;
    for (const QJsonValue &v : c.value("causes").toArray())
        all += v.toObject().value("detail").toString() + " ";
    return all;
}

} // namespace

MS_CASE(bams_own_values_are_the_same_as_ours)
{
    Session s = bam();
    s.reported = {"BAM", {{"ReH", "379", "MPa"}, {"Rm", "504", ""}, {"E", "199", "GPa"}, {"Fm", "60.70", "kN"}}};
    for (const char *id : {"ReH", "Rm", "E"}) {
        const auto c = compared(s, id);
        MS_CHECK(c.value("status").toString() == "same");
        MS_CHECK(!c.contains("causes"));
        MS_CHECK(differenceText(c) == "the same");
    }
    // The highest force in BAM's exported file is 60.666 kN, not the 60.70 of
    // its protocol: a difference, and too small to look for a cause.
    const auto f = compared(s, "Fm");
    MS_CHECK(f.value("status").toString() == "differs");
    MS_CHECK(f.value("causes").toArray().isEmpty());
    MS_CHECK(f.value("detail").toString().contains("Less than 0.5 %"));
}

MS_CASE(a_difference_is_theirs_less_ours_and_says_which_way)
{
    Session s = bam();
    s.reported.values = {{"Rm", "554.4", "N/mm2"}};  // 10 % over BAM's 504
    const auto c = compared(s, "Rm");
    MS_CHECK(c.value("status").toString() == "differs");
    MS_NEAR(c.value("difference").toDouble(), 50.4e6, 0.6e6);
    MS_NEAR(c.value("difference_rel").toDouble(), 0.10, 0.0015);
    MS_CHECK(differenceText(c) == "10 % higher");
    s.reported.values = {{"Rm", "453.6", "MPa"}};
    MS_CHECK(differenceText(compared(s, "Rm")) == "9.9 % lower");
}

MS_CASE(a_lower_yield_given_as_the_upper_is_named)
{
    Session s = bam();
    MS_REQUIRE(s.analyse());
    const double rel = s.analysis()->result.results.at("ReL").value;
    s.reported.values = {{"ReH", QString::number(rel / 1e6, 'f', 0), "MPa"}};
    const auto c = compared(s, "ReH");
    MS_CHECK(c.value("status").toString() == "differs");
    MS_CHECK(hasCause(c, "other-result"));
    MS_CHECK(causes(c).contains("MatterSense's ReL"));
}

MS_CASE(another_cross_section_is_worked_out_from_the_strengths)
{
    // BAM's values, and a cross-section typed 5 % too large: 126.466 mm2.
    Session s = bam(126.466);
    s.reported.values = {{"ReH", "379", "MPa"}, {"Rm", "504", "MPa"}, {"Fm", "60.70", "kN"}};
    const auto c = compared(s, "Rm");
    MS_REQUIRE(hasCause(c, "cross-section"));
    MS_CHECK(causes(c).contains("120.") && causes(c).contains("126.5 mm2"));
    MS_CHECK(causes(c).contains("the maximum force is the same"));
    MS_CHECK(hasCause(compared(s, "ReH"), "cross-section"));
    // One strength alone says nothing about the cross-section.
    s.reported.values = {{"Rm", "504", "MPa"}};
    MS_CHECK(!hasCause(compared(s, "Rm"), "cross-section"));
    // Nor do two that are off by different factors.
    s.reported.values = {{"ReH", "379", "MPa"}, {"Rm", "440", "MPa"}};
    MS_CHECK(!hasCause(compared(s, "Rm"), "cross-section"));
}

MS_CASE(bams_strip_with_a_kink_is_explained_by_the_part_before_it)
{
    // Zd3's recording starts with a kink (docs/validation/phase-1.md): the
    // procedure's window runs across it and gives 158.7 GPa. BAM reports 195.
    Session s;
    s.profile = "iso-6892-1-2019";
    MS_REQUIRE(s.openData(fixture("bam-s355/Zd3.csv")).isEmpty());
    s.specimen.shape = Specimen::Shape::GivenArea;
    s.specimen.area = 120.7e-6;
    s.reported.values = {{"E", "195", "GPa"}};
    const auto c = compared(s, "E");
    MS_CHECK(differenceText(c) == "23 % higher");
    MS_REQUIRE(hasCause(c, "modulus-window"));
    MS_CHECK(causes(c).contains("from 0 to 0.05 % strain"));
}

MS_CASE(the_usual_parts_of_a_metals_curve_stop_before_it_yields)
{
    // 300 GPa is no part of this curve; what is offered instead must be
    // steel's stiffness, not the slope of its yield plateau.
    Session s = bam();
    s.reported.values = {{"E", "300", "GPa"}};
    const auto c = compared(s, "E");
    const QString d = c.value("detail").toString();
    const QRegularExpression re("give ([0-9.]+) GPa to ([0-9.]+) GPa");
    const auto m = re.match(d);
    MS_REQUIRE(m.hasMatch());
    MS_CHECK(m.captured(1).toDouble() > 180 && m.captured(2).toDouble() < 215);
}

MS_CASE(units_written_wrongly_are_named)
{
    Session s = bam();
    s.reported.values = {{"Rm", "504", "GPa"}, {"Fm", "60.7", "N"}, {"E", "28.86", "GPa"}, {"ReH", "38.65", "MPa"}};
    MS_CHECK(causes(compared(s, "Rm")).contains("1000 times MatterSense's"));
    MS_CHECK(causes(compared(s, "Fm")).contains("a thousandth of MatterSense's"));
    MS_CHECK(causes(compared(s, "E")).contains("ksi"));        // 199 GPa = 28.86 Msi
    MS_CHECK(causes(compared(s, "ReH")).contains("kgf/mm2"));  // 379 MPa = 38.65 kgf/mm2
}

MS_CASE(a_stiffness_from_another_part_of_the_curve_is_named)
{
    // A curve with a kink: 100 GPa to 0.1 % strain, 50 GPa from there. A line
    // over 0.10 to 0.30 % gives 50 GPa; ISO 527's 0.05 to 0.25 % lies between.
    QTemporaryDir dir;
    QFile f(dir.filePath("kink.csv"));
    MS_REQUIRE(f.open(QIODevice::WriteOnly));
    f.write("Force (N);Strain (%)\n");
    for (int i = 0; i <= 1000; ++i) {
        const double e = i * 1e-5;  // to 1 %
        const double stress = e < 1e-3 ? 100e3 * e : 100 + 50e3 * (e - 1e-3);
        f.write(QByteArray::number(stress * 10, 'g', 12) + ";" + QByteArray::number(e * 100, 'g', 12) + "\n");
    }
    f.close();
    Session s;
    s.profile = "iso-527-1-2019";
    MS_REQUIRE(s.openData(f.fileName()).isEmpty());
    s.specimen.shape = Specimen::Shape::GivenArea;
    s.specimen.area = 10e-6;
    s.reported.values = {{"Et", "50000", "MPa"}};
    auto c = compared(s, "Et");
    MS_REQUIRE(hasCause(c, "modulus-window"));
    MS_CHECK(causes(c).contains("from 0.1 to 0.3 % strain") || causes(c).contains("from 0.2 to 0.5 % strain"));
    // A value no part of the curve gives is said to be unexplained, with
    // what the usual parts do give.
    s.reported.values = {{"Et", "141000", "MPa"}};
    c = compared(s, "Et");
    MS_CHECK(c.value("causes").toArray().isEmpty());
    MS_CHECK(c.value("detail").toString().contains("None of the usual causes"));
    MS_CHECK(c.value("detail").toString().contains("100000 MPa"));
}

MS_CASE(the_other_zero_point_is_named)
{
    // Bluehill-like toe: 0.5 % of strain before the load comes on, then
    // 10 GPa to 1 % more strain and a break. From the recorded zero the
    // strain at the maximum is 1.5 %, from the elastic line 1.0 %.
    QTemporaryDir dir;
    QFile f(dir.filePath("toe.csv"));
    MS_REQUIRE(f.open(QIODevice::WriteOnly));
    f.write("Force (N);Strain (%)\n");
    for (int i = 0; i <= 1500; ++i) {
        const double e = i * 1e-5;
        f.write(QByteArray::number(e < 0.005 ? 0.0 : 10e3 * (e - 0.005) * 10, 'g', 12) + ";"
                + QByteArray::number(e * 100, 'g', 12) + "\n");
    }
    f.write("1;1.501\n0.5;1.502\n");
    f.close();
    Session s;
    s.profile = "iso-6892-1-2019";
    MS_REQUIRE(s.openData(f.fileName()).isEmpty());
    s.specimen.shape = Specimen::Shape::GivenArea;
    s.specimen.area = 10e-6;
    MS_REQUIRE(s.analyse());
    if (!s.analysis()->result.results.at("Agt").determined) {
        // No proof strength on this curve, so the metal procedure refuses;
        // the plastics one counts from the recorded zero.
        s.profile = "iso-527-1-2019";
        s.modulusWindow = std::make_pair(0.006, 0.014);
        MS_REQUIRE(s.analyse());
    }
    const char *id = s.profile.startsWith("iso-527") ? "epsilon_m" : "Agt";
    const double ours = s.analysis()->result.results.at("Agt").value;
    s.reported.values = {{id, std::fabs(ours - 0.015) < 1e-4 ? "1.0" : "1.5", "%"}};
    const auto c = compared(s, id);
    MS_CHECK(c.value("status").toString() == "differs");
    MS_CHECK(hasCause(c, "zero-point"));
}

MS_CASE(what_cannot_be_compared_says_so)
{
    Session s = bam();
    s.reported.values = {{"A", "24.5", "%"}, {"Rm", "about 500", "MPa"}, {"ReH", "379", "furlong"}, {"Rm9", "1", ""}};
    MS_REQUIRE(s.analyse());
    const auto &doc = s.analysis()->doc;
    MS_CHECK(reportedFor(doc, "A").value("status").toString() == "not-determined");  // extensometer off early
    MS_CHECK(reportedFor(doc, "Rm").value("status").toString() == "unreadable");
    MS_CHECK(reportedFor(doc, "ReH").value("detail").toString().contains("furlong"));
    MS_CHECK(reportedFor(doc, "Rm9").value("status").toString() == "unreadable");
}

MS_CASE(a_typed_value_is_read_with_its_unit)
{
    const auto a = parseReported("E", " 205 GPa ");
    MS_REQUIRE(a.has_value());
    MS_CHECK(a->value == "205" && a->unit == "GPa");
    const auto b = parseReported("A", "24,5%");
    MS_REQUIRE(b.has_value());
    MS_CHECK(b->value == "24,5" && b->unit == "%");
    const auto c = parseReported("Rm", "504 N/mm2");
    MS_REQUIRE(c.has_value());
    MS_CHECK(c->unit == "N/mm2");
    MS_CHECK(parseReported("Rm", "504")->unit.isEmpty());
    for (const char *bad : {"", "about 5", "5 6", "MPa", "1.2.3", "504 +- 3 MPa"})
        MS_CHECK(!parseReported("Rm", bad).has_value());
}

MS_CASE(the_results_do_not_change_when_values_are_reported)
{
    Session s = bam();
    MS_REQUIRE(s.analyse());
    const QJsonValue before = s.analysis()->doc.value("results");
    s.reported.values = {{"E", "150", "GPa"}, {"ReH", "300", "MPa"}};
    MS_REQUIRE(s.analyse());
    MS_CHECK(s.analysis()->doc.value("results") == before);
}

MS_CASE(bluehills_own_results_are_offered_and_a_table_of_waveforms_is_not)
{
    const auto t = readTable(fixture("instron/bluehill-universal-results.csv"));
    MS_REQUIRE(t.table.has_value());
    const auto r = reportedInFile(*t.table, "iso-6892-1-2019");
    MS_REQUIRE(r.values.size() == 3);
    QStringList all;
    for (const auto &v : r.values)
        all << v.result + "=" + v.value + " " + v.unit;
    all.sort();
    MS_CHECK(all == QStringList({"E=143.72 MPa", "Fm=285.30 N", "Rm=2.33 MPa"}));
    MS_CHECK(reportedInFile(*t.table, "iso-604-2002").values.empty());
    // Under the plastics procedure the same quantities have other names.
    all.clear();
    for (const auto &v : reportedInFile(*t.table, "iso-527-1-2019").values)
        all << v.result;
    all.sort();
    MS_CHECK(all == QStringList({"Et", "sigma_m"}));
    // With a second row, a mean or another specimen, whose is not known.
    Table two = *t.table;
    two.results.push_back({two.results[0].table, "Mean", "Maximum Force", "N", "290.00"});
    MS_CHECK(reportedInFile(two, "iso-6892-1-2019").values.empty());
    const auto m = readTable(fixture("mts/mts793-german.dat"));
    MS_REQUIRE(m.table.has_value());
    MS_CHECK(reportedInFile(*m.table, "iso-6892-1-2019").values.empty());
}

MS_CASE(the_record_and_the_report_keep_the_reported_values_as_typed)
{
    Session s = bam();
    s.reported = {"doi:10.5281/zenodo.6778336 <b>", {{"E", "199,0", "GPa"}, {"Rm", "554.4", ""}}};
    MS_REQUIRE(s.analyse());
    const QString html = reportHtml(s.analysis()->doc, s.specimen, {});
    MS_CHECK(html.contains("199,0 GPa") && html.contains("554.4 MPa") && html.contains("10 % higher"));
    MS_CHECK(html.contains("zenodo.6778336 &lt;b&gt;"));
    QTemporaryDir dir;
    MS_REQUIRE(s.saveRecord(dir.filePath("r")).isEmpty());
    Session r;
    MS_REQUIRE(r.openRecord(dir.filePath("r")).isEmpty());
    MS_CHECK(r.reported.from == s.reported.from);
    MS_REQUIRE(r.reported.values.size() == 2);
    MS_CHECK(r.reported.values[0].value == "199,0" && r.reported.values[1].unit.isEmpty());
    MS_CHECK(r.analysis()->doc.value("reported_values") == s.analysis()->doc.value("reported_values"));
    // Another file is another test: nothing carried over.
    MS_REQUIRE(r.openData(fixture("bam-s355/Zx3.csv")).isEmpty());
    MS_CHECK(r.reported.values.empty() && r.reported.from.isEmpty());
}

int main() { return ms::test::run(); }
