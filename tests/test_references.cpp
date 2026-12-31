// Reference curves: a digitised curve from PlotTracer, drawn beside the
// test's own for comparison (ROADMAP Phase 4).
//
// The fixture was written by PlotTracer's own JSON exporter
// (tools/fixtures/make_plottracer_export.test.ts), so the importer is
// tested on the real format: series of points keyed by axis label, nulls
// for unmeasured points, an error-bar series carrying a relation.

#include "core/References.h"
#include "core/Session.h"
#include "check.h"

#include <QFile>
#include <QJsonArray>
#include <QTemporaryDir>

#include <cmath>
#include <cstdio>

using namespace ms::core;

#ifndef MS_FIXTURES
#error "MS_FIXTURES must point at tests/fixtures"
#endif

namespace {

QString fixture(const char *rel) { return QString(MS_FIXTURES) + "/" + rel; }
const char *kSeries = "aluminium-like curve, made up for the fixture";

Session tension()
{
    Session s;
    s.profile = "iso-6892-1-2019";
    s.openData(fixture("synthetic/ro-continuous.csv"));
    s.specimen.shape = Specimen::Shape::GivenArea;
    s.specimen.area = 78.54e-6;
    s.specimen.gaugeLength = 50e-3;
    return s;
}

} // namespace

MS_CASE(a_plottracer_export_lists_its_curves_and_columns)
{
    QString err;
    const auto f = readPlotTracer(fixture("plottracer/curve-export.json"), &err);
    MS_REQUIRE(f.has_value());
    MS_REQUIRE(f->series.size() == 2);
    const PlotTracerSeries &s = f->series[0];
    MS_CHECK(s.name == kSeries);
    MS_CHECK(s.relation.isEmpty());
    MS_CHECK(f->series[1].relation == "upper");  // an error bar, not a curve
    MS_CHECK(s.columns.contains("Strain (%)") && s.columns.contains("Stress (MPa)"));
    // Eleven points, one with no stress: the gap is not a zero.
    MS_CHECK(s.points == 11);
    MS_CHECK(f->sha256.size() == 64);
}

MS_CASE(the_strain_and_stress_columns_are_guessed_from_their_names)
{
    QString err;
    const auto f = readPlotTracer(fixture("plottracer/curve-export.json"), &err);
    MS_REQUIRE(f.has_value());
    const auto g = guessReferenceColumns(f->series[0]);
    MS_CHECK(g.strainColumn == "Strain (%)");
    MS_CHECK(g.stressColumn == "Stress (MPa)");
    MS_CHECK(g.strainUnit == "%");
    MS_CHECK(g.stressUnit == "MPa");
}

MS_CASE(a_reference_curve_is_read_in_si_without_its_gaps)
{
    Session s = tension();
    MS_REQUIRE(s.addReferenceCurve(fixture("plottracer/curve-export.json"), kSeries, "Strain (%)",
                                   "%", "Stress (MPa)", "MPa")
                   .isEmpty());
    MS_REQUIRE(s.references.size() == 1);
    const ReferenceCurve &r = s.references[0];
    MS_CHECK(r.strain.size() == 10);  // the point with no stress is left out
    MS_NEAR(r.strain[6], 0.04, 1e-15);
    MS_NEAR(r.stress[6], 315e6, 1e-6);
    MS_NEAR(r.strain.back(), 0.10, 1e-15);
    MS_NEAR(r.stress.back(), 326e6, 1e-6);
    MS_REQUIRE(s.analyse());
    // The results say what was drawn beside the curve, and from where.
    const QJsonArray refs = s.analysis()->doc.value("reference_curves").toArray();
    MS_REQUIRE(refs.size() == 1);
    MS_CHECK(refs[0].toObject().value("series").toString() == kSeries);
}

MS_CASE(what_cannot_be_a_reference_is_refused_with_why)
{
    Session s = tension();
    const QString file = fixture("plottracer/curve-export.json");
    MS_CHECK(s.addReferenceCurve(file, "no such series", "Strain (%)", "%", "Stress (MPa)", "MPa")
                 .contains("no such series"));
    MS_CHECK(s.addReferenceCurve(file, "upper bound", "Strain (%)", "%", "Stress (MPa)", "MPa")
                 .contains("error bar"));
    MS_CHECK(s.addReferenceCurve(file, kSeries, "Strain (%)", "furlong", "Stress (MPa)", "MPa")
                 .contains("furlong"));
    MS_CHECK(!s.addReferenceCurve(fixture("profiles/user-polymer.json"), kSeries, "x", "%", "y", "MPa")
                  .isEmpty());
    MS_CHECK(s.references.empty());
}

MS_CASE(a_reference_curve_comes_back_with_the_record_byte_for_byte)
{
    Session s = tension();
    MS_REQUIRE(s.addReferenceCurve(fixture("plottracer/curve-export.json"), kSeries, "Strain (%)",
                                   "%", "Stress (MPa)", "MPa")
                   .isEmpty());
    MS_REQUIRE(s.analyse());
    QTemporaryDir dir;
    MS_REQUIRE(s.saveRecord(dir.filePath("r")).isEmpty());

    Session r;
    MS_REQUIRE(r.openRecord(dir.filePath("r")).isEmpty());
    MS_CHECK(r.notices().isEmpty());
    if (!r.notices().isEmpty())
        std::printf("  notices: %s\n", qPrintable(r.notices().join(" | ")));
    MS_REQUIRE(r.references.size() == 1);
    MS_CHECK(r.references[0].sha256 == s.references[0].sha256);
    MS_CHECK(r.references[0].stress == s.references[0].stress);
    MS_CHECK(r.references[0].file.startsWith(dir.filePath("r")));
}

int main() { return ms::test::run(); }
