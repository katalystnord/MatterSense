// The methods text for a paper: every number in it is the fixture's own
// (tests/fixtures/modes/*.json, bam-s355), typed here by hand.
//
// NEGATIVE CHECKS, 2027-01-01, each seen red: the user's window described
// as the procedure's; the zero point always said to be the recorded one;
// undetermined results left out; the span and the loading span swapped.

#include "core/Methods.h"
#include "core/Session.h"
#include "check.h"

#include <QFile>
#include <QRegularExpression>

#include <cstdio>

using namespace ms::core;

namespace {

QString fixture(const char *rel) { return QString(MS_FIXTURES) + "/" + rel; }

Session bam()
{
    Session s;
    s.profile = "iso-6892-1-2019";
    s.openData(fixture("bam-s355/Zx2.csv"));
    s.specimen.shape = Specimen::Shape::GivenArea;
    s.specimen.area = 120.443771e-6;
    return s;
}

bool says(const QString &text, const char *what)
{
    const bool ok = text.contains(what);
    if (!ok)
        std::printf("  missing: %s\n  in: %s\n", what, qPrintable(text));
    return ok;
}

} // namespace

MS_CASE(a_steel_strip_is_described_as_it_was_analyzed)
{
    Session s = bam();
    MS_CHECK(methodsText(s).isEmpty());  // nothing before the analysis
    MS_REQUIRE(s.analyse());
    const QString t = methodsText(s);
    MS_CHECK(says(t, "tensile test was analyzed with MatterSense "));
    MS_CHECK(says(t, "ISO 6892-1:2019"));
    MS_CHECK(says(t, "120.4 mm2"));
    MS_CHECK(says(t, "strain is as recorded"));       // the column is in %
    MS_CHECK(says(t, "offset by 0.2 % strain"));
    // The extensometer came off early: what it cannot give is named.
    MS_CHECK(says(t, "Not determined from this test: Agt, Ag, At and A."));
    MS_CHECK(!t.contains("The break is"));
    MS_CHECK(says(t, "conformity to it is not claimed"));
    MS_CHECK(says(t, "b42ee320bc2576907febec0abe6a346a7f4ba505d21051a4a824cf1d33e18ca9"));
}

MS_CASE(a_window_the_user_chose_is_said_to_be_theirs)
{
    Session s = bam();
    s.modulusWindow = std::make_pair(-0.0005, 0.0002);
    MS_REQUIRE(s.analyse());
    const QString t = methodsText(s);
    MS_CHECK(says(t, "between -0.05 and 0.02 % strain as recorded, chosen by the user"));
}

MS_CASE(four_point_bending_gives_both_spans_and_where_the_deflection_was_read)
{
    Session s;
    s.profile = "iso-14125-1998-four-point";
    MS_REQUIRE(s.openData(fixture("modes/beam-4pt.csv")).isEmpty());
    s.specimen.shape = Specimen::Shape::Rectangular;
    s.specimen.width = 15.3e-3;
    s.specimen.thickness = 2.7e-3;
    s.fixture.span = 81e-3;
    s.fixture.loadingSpan = 27e-3;
    s.fixture.deflectionAt = Fixture::DeflectionAt::LoadingPoints;
    MS_REQUIRE(s.analyse());
    const QString t = methodsText(s);
    MS_CHECK(says(t, "four-point bending test"));
    MS_CHECK(says(t, "15.3 mm wide and 2.7 mm thick on a support span of 81 mm, loaded at two points 27 mm apart"));
    MS_CHECK(says(t, "deflection measured at the loading points"));
    MS_CHECK(says(t, "between 0.05 and 0.25 % strain"));  // ISO 14125's window
}

MS_CASE(a_foam_says_where_its_strain_starts)
{
    Session s;
    s.profile = "iso-844-2021";
    MS_REQUIRE(s.openData(fixture("modes/foam.csv")).isEmpty());
    s.specimen.shape = Specimen::Shape::Rectangular;
    s.specimen.width = 50e-3;
    s.specimen.thickness = 49.6e-3;
    s.specimen.gaugeLength = 49.8e-3;
    MS_REQUIRE(s.analyse());
    const QString t = methodsText(s);
    MS_CHECK(says(t, "compression test"));
    MS_CHECK(says(t, "the deformation over the original length, 49.8 mm"));
    MS_CHECK(says(t, "the steepest over any 1 % of strain"));
    MS_CHECK(says(t, "counted from where that line meets zero stress"));
}

MS_CASE(the_citation_is_the_one_the_readme_gives)
{
    QFile f(QString(MS_SOURCE_DIR) + "/README.md");
    MS_REQUIRE(f.open(QIODevice::ReadOnly));
    QString readme = QString::fromUtf8(f.readAll()).remove('*').replace("\n> ", " ");
    MS_CHECK(readme.contains(citation()));
    if (!readme.contains(citation()))
        std::printf("  not in the README: %s\n", qPrintable(citation()));
}

int main() { return ms::test::run(); }
