// Exports for other tools: the hardening curve for FreeCAD and CalculiX,
// the FreeCAD material card, the curve as VTK XML (.vtp) and the curve as
// CSV for spreadsheets.
//
// The hardening curve's expected values come from
// tools/fixtures/make_exports.py (closed form, not MatterSense's code). The
// .vtp is read back with VTK's own XML reader, the one GridForge, PyVista
// and ParaView use.
//
// The curve CSV cases were written first and seen red against a stub; each
// part was then broken in turn (see the NEGATIVE CHECKS block of
// 2026-12-16 in tests/CMakeLists.txt).

#include "core/Exports.h"
#include "core/Session.h"
#include "check.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <vtkDataArray.h>
#include <vtkFieldData.h>
#include <vtkNew.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkXMLPolyDataReader.h>

#include <cmath>
#include <cstdio>

using namespace ms::core;

#ifndef MS_FIXTURES
#error "MS_FIXTURES must point at tests/fixtures"
#endif

namespace {

QString fixture(const char *rel) { return QString(MS_FIXTURES) + "/" + rel; }

Session tension(const char *file = "synthetic/ro-continuous.csv", double area = 78.54e-6)
{
    Session s;
    s.profile = "iso-6892-1-2019";
    s.openData(fixture(file));
    s.specimen.shape = Specimen::Shape::GivenArea;
    s.specimen.area = area;
    s.specimen.gaugeLength = 50e-3;
    s.specimen.material = "RO test steel";
    s.analyse();
    return s;
}

QJsonArray expectedPoints()
{
    QFile f(fixture("exports/ro-hardening.json"));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object().value("points").toArray();
}

} // namespace

MS_CASE(the_hardening_curve_matches_the_closed_form)
{
    const Session s = tension();
    MS_REQUIRE(s.analysis().has_value());
    const Hardening h = hardeningCurve(*s.analysis(), 20);
    MS_REQUIRE(h.error.isEmpty());
    if (!h.error.isEmpty())
        std::printf("  %s\n", qPrintable(h.error));
    const QJsonArray want = expectedPoints();
    MS_REQUIRE(want.size() == 20);
    MS_REQUIRE(h.points.size() == 20);
    MS_CHECK(h.yieldResult == "Rp0.2");
    for (int i = 0; i < 20; ++i) {
        const QJsonObject w = want[i].toObject();
        // 0.2 MPa: the modulus is fitted, not given, and Rp0.2 is found
        // within 0.05 MPa (tension_on_synthetic_curves).
        MS_NEAR(h.points[i].trueStress * 1e-6, w.value("true_stress_MPa").toDouble(), 0.2);
        MS_NEAR(h.points[i].plasticStrain, w.value("plastic_strain").toDouble(), 2e-5);
    }
    MS_CHECK(h.points.front().plasticStrain == 0.0);
}

// BAM's S355 strip: the extensometer came off at 3.9 % strain, long before
// the maximum force. The curve ends where the strain does, and says so.
MS_CASE(the_hardening_curve_ends_where_the_strain_was_last_measured)
{
    Session s;
    s.profile = "iso-6892-1-2019";
    MS_REQUIRE(s.openData(fixture("bam-s355/Zx2.csv")).isEmpty());
    s.specimen.shape = Specimen::Shape::GivenArea;
    s.specimen.area = 120.444e-6;
    MS_REQUIRE(s.analyse());
    const Hardening h = hardeningCurve(*s.analysis(), 20);
    MS_CHECK(h.error.isEmpty());
    MS_REQUIRE(h.points.size() == 20);
    // By hand from the file's last strain, 3.904 %, counted from where the
    // elastic line meets zero stress, about -0.06 % on the chart:
    // ln(1.0396) = 0.0388, less 460 MPa / 198.9 GPa = 0.0023.
    MS_NEAR(h.points.back().plasticStrain, 0.0365, 0.0004);
    // Engineering stress there is 400 to 504 MPa (the maximum comes later).
    MS_CHECK(h.points.back().trueStress > 400e6 * 1.039 && h.points.back().trueStress < 504e6 * 1.039);
    MS_CHECK(h.notes.join(' ').contains("measured to 4.0 %"));
    MS_CHECK(!h.notes.join(' ').contains("necking excluded"));
}

MS_CASE(a_yield_drop_is_kept_from_lowering_the_hardening_curve_and_said)
{
    // The discontinuous fixture: ReH, a plateau with a planted lowest point,
    // then hardening. Initial yield is ReL; stress never falls along the
    // curve, and the notes say points were raised.
    Session s;
    s.profile = "iso-6892-1-2019";
    s.openData(fixture("synthetic/discontinuous.csv"));
    s.specimen.shape = Specimen::Shape::GivenArea;
    s.specimen.area = 120.64e-6;
    s.specimen.gaugeLength = 50e-3;
    MS_REQUIRE(s.analyse());
    // 400 points: about two per wave of the fixture's plateau, so its dips
    // are sampled (at 40 the plateau gets one or two points and no dip).
    const Hardening h = hardeningCurve(*s.analysis(), 400);
    MS_REQUIRE(h.error.isEmpty());
    MS_CHECK(h.yieldResult == "ReL");
    for (std::size_t i = 1; i < h.points.size(); ++i) {
        MS_CHECK(h.points[i].trueStress >= h.points[i - 1].trueStress);
        MS_CHECK(h.points[i].plasticStrain > h.points[i - 1].plasticStrain
                 || (i == 1 && h.points[i].plasticStrain >= 0));
    }
    MS_CHECK(!h.notes.filter("raised").isEmpty());
}

MS_CASE(bending_has_no_hardening_curve_and_says_why)
{
    Session s;
    s.profile = "iso-178-2019";
    s.openData(fixture("modes/beam-3pt.csv"));
    s.specimen.width = 10.2e-3;
    s.specimen.thickness = 4.1e-3;
    s.fixture.span = 64e-3;
    MS_REQUIRE(s.analyse());
    const Hardening h = hardeningCurve(*s.analysis());
    MS_CHECK(h.points.empty());
    MS_CHECK(h.error.contains("tension"));
}

MS_CASE(yield_points_and_the_plastic_block_are_in_mpa)
{
    const Session s = tension();
    const Hardening h = hardeningCurve(*s.analysis(), 20);
    const QStringList y = yieldPoints(h);
    MS_REQUIRE(y.size() == 20);
    MS_CHECK(y.front().startsWith("301.0") || y.front().startsWith("301.1"));
    MS_CHECK(y.front().endsWith(", 0"));
    const QString inp = calculixPlastic(h);
    MS_CHECK(inp.contains("*PLASTIC\n"));
    MS_CHECK(!inp.contains("HARDENING=KINEMATIC"));
    MS_CHECK(inp.contains("** "));               // comments say where it came from
    MS_CHECK(inp.contains("ro-continuous.csv"));
    MS_CHECK(calculixPlastic(h, true).contains("*PLASTIC, HARDENING=KINEMATIC"));
    // Every data line of the block is "stress, strain".
    int data = 0;
    for (const QString &l : inp.split('\n'))
        if (!l.startsWith("*") && !l.trimmed().isEmpty())
            ++data;
    MS_CHECK(data == 20);
}

MS_CASE(the_curve_reads_back_in_vtk_with_its_arrays_and_results)
{
    const Session s = tension();
    QTemporaryDir dir;
    const QString path = dir.filePath("curve.vtp");
    QFile f(path);
    MS_REQUIRE(f.open(QIODevice::WriteOnly));
    f.write(curveVtp(*s.analysis()).toUtf8());
    f.close();

    vtkNew<vtkXMLPolyDataReader> r;
    r->SetFileName(path.toLocal8Bit().constData());
    r->Update();
    vtkPolyData *pd = r->GetOutput();
    MS_REQUIRE(pd != nullptr);
    const vtkIdType n = vtkIdType(s.analysis()->stress.size());
    MS_CHECK(pd->GetNumberOfPoints() == n);
    MS_CHECK(pd->GetNumberOfLines() == 1);
    vtkDataArray *stress = pd->GetPointData()->GetArray("stress_Pa");
    vtkDataArray *force = pd->GetPointData()->GetArray("force_N");
    MS_REQUIRE(stress && force);
    const vtkIdType k = n / 2;
    // The SI data exactly as computed (written with 17 digits).
    MS_CHECK(stress->GetTuple1(k) == s.analysis()->stress[std::size_t(k)]);
    // Ready for a line chart, in the units a reader expects.
    vtkDataArray *pct = pd->GetPointData()->GetArray("strain_percent");
    vtkDataArray *mpa = pd->GetPointData()->GetArray("stress_MPa");
    MS_REQUIRE(pct && mpa);
    // Plotting arrays to 8 significant digits.
    MS_NEAR(mpa->GetTuple1(k), s.analysis()->stress[std::size_t(k)] * 1e-6,
            1e-7 * std::fabs(s.analysis()->stress[std::size_t(k)] * 1e-6));
    MS_NEAR(pct->GetTuple1(k), s.analysis()->strain[std::size_t(k)] * 100.0,
            1e-7 * std::fabs(s.analysis()->strain[std::size_t(k)] * 100.0));
    vtkDataArray *rm = pd->GetFieldData()->GetArray("Rm_Pa");
    MS_REQUIRE(rm != nullptr);
    MS_NEAR(rm->GetTuple1(0), 500e6, 1e3);
}

MS_CASE(the_pmd_json_ld_carries_each_result_with_its_class_and_unit)
{
    const Session s = tension();
    QString err;
    const QString text = pmdJsonLd(*s.analysis(), s.specimen, &err);
    MS_REQUIRE(err.isEmpty());
    const QJsonObject doc = QJsonDocument::fromJson(text.toUtf8()).object();
    MS_CHECK(doc.value("@context").toObject().value("tto").toString() == "https://w3id.org/pmd/tto/");
    // Index the graph by type.
    QJsonObject rm, rmDatum, process;
    for (const QJsonValue &v : doc.value("@graph").toArray()) {
        const QJsonObject o = v.toObject();
        if (o.value("@type").toString() == "pmd:PMD_0000974")
            process = o;
        if (o.value("@type").toString() == "tto:TTO_0000053")
            rm = o;
    }
    MS_REQUIRE(!process.isEmpty() && !rm.isEmpty());
    for (const QJsonValue &v : doc.value("@graph").toArray()) {
        const QJsonObject o = v.toObject();
        if (o.value("obo:IAO_0000221").toObject().value("@id") == rm.value("@id"))
            rmDatum = o;
    }
    MS_REQUIRE(!rmDatum.isEmpty());
    const QJsonObject spec = rmDatum.value("obo:OBI_0001938").toObject();
    MS_NEAR(spec.value("obo:OBI_0001937").toObject().value("@value").toDouble(), 500.0, 1e-3);
    MS_CHECK(spec.value("obo:IAO_0000039").toObject().value("@id").toString() == "unit:MegaPA");
    MS_CHECK(process.value("rdfs:comment").toString().contains("not to the standard"));
    // The QUDT IRIs PMD's own example gets wrong (they do not resolve).
    MS_CHECK(!text.contains("unit:MegaPa\"") && !text.contains("unit:GigaPa\""));
    // Rp0.1 is not in the profile; At has no class: named as left out.
    MS_CHECK(process.value("rdfs:comment").toString().contains("At"));
}

MS_CASE(compression_and_bending_are_not_exported_to_pmd_and_say_why)
{
    Session s;
    s.profile = "iso-178-2019";
    s.openData(fixture("modes/beam-3pt.csv"));
    s.specimen.width = 10.2e-3;
    s.specimen.thickness = 4.1e-3;
    s.fixture.span = 64e-3;
    MS_REQUIRE(s.analyse());
    QString err;
    MS_CHECK(pmdJsonLd(*s.analysis(), s.specimen, &err).isEmpty());
    MS_CHECK(err.contains("tensile"));
}

MS_CASE(a_saved_record_carries_its_curve_as_vtp)
{
    Session s = tension();
    QTemporaryDir dir;
    MS_REQUIRE(s.saveRecord(dir.filePath("r")).isEmpty());
    const QString vtp = dir.filePath("r/results/curve.vtp");
    MS_REQUIRE(QFile::exists(vtp));
    QFile m(dir.filePath("r/manifest.msrec"));
    MS_REQUIRE(m.open(QIODevice::ReadOnly));
    const QByteArray manifest = m.readAll();
    MS_CHECK(manifest.contains("results/curve.vtp"));
    vtkNew<vtkXMLPolyDataReader> r;
    r->SetFileName(vtp.toLocal8Bit().constData());
    r->Update();
    MS_CHECK(r->GetOutput()->GetNumberOfPoints() == vtkIdType(s.analysis()->stress.size()));
    // Reopened, the record reports nothing changed or added.
    Session o;
    MS_REQUIRE(o.openRecord(dir.filePath("r")).isEmpty());
    MS_CHECK(o.notices().isEmpty());
}

// --- The curve as CSV, for spreadsheets (exports-v1 section 3a) -------------

namespace {

struct CsvCurve {
    QStringList comments;  // the "# " lines, without the marker
    QStringList header;
    std::vector<QStringList> rows;
};

CsvCurve readCsv(const QString &text)
{
    CsvCurve c;
    const QStringList lines = text.split('\n', Qt::SkipEmptyParts);
    for (const QString &l : lines) {
        if (c.header.isEmpty() && l.startsWith("# "))
            c.comments << l.mid(2);
        else if (c.header.isEmpty())
            c.header = l.split(',');
        else
            c.rows.push_back(l.split(',', Qt::KeepEmptyParts));
    }
    return c;
}

} // namespace

MS_CASE(the_curve_csv_holds_every_sample_in_si_and_for_plotting)
{
    Session s = tension();
    MS_REQUIRE(s.analysis().has_value());
    const Analysis &a = *s.analysis();
    const CsvCurve c = readCsv(curveCsv(a));
    MS_CHECK(c.header == QStringList({"strain", "stress_Pa", "force_N", "strain_percent",
                                      "stress_MPa", "t_source_s"}));
    MS_REQUIRE(c.rows.size() == a.stress.size());
    bool exact = true, plot = true, time = true, widths = true;
    for (std::size_t i = 0; i < c.rows.size(); ++i) {
        const QStringList &r = c.rows[i];
        if (r.size() != c.header.size()) {
            widths = false;
            continue;
        }
        // The SI columns read back to the very double analysed.
        exact = exact && r[0].toDouble() == a.strain[i] && r[1].toDouble() == a.stress[i]
                && r[2].toDouble() == a.imported.input.force[i];
        plot = plot && std::abs(r[3].toDouble() - a.strain[i] * 100) <= 1e-7 * std::abs(a.strain[i] * 100) + 1e-12
               && std::abs(r[4].toDouble() - a.stress[i] * 1e-6) <= 1e-7 * std::abs(a.stress[i] * 1e-6) + 1e-12;
        time = time && r[5].toDouble() == a.imported.time[i];
    }
    MS_CHECK(widths);
    MS_CHECK(exact);
    MS_CHECK(plot);
    MS_CHECK(time);
    // The fixture's own time column (time_s), every 0.05 s from 0.
    MS_CHECK(c.rows[1][5].toDouble() == 0.05);
}

MS_CASE(the_curve_csv_says_where_it_came_from_and_what_was_found)
{
    Session s = tension();
    MS_REQUIRE(s.analysis().has_value());
    const Analysis &a = *s.analysis();
    const CsvCurve c = readCsv(curveCsv(a));
    const QString said = c.comments.join('\n');
    const QString sha = a.doc.value("source").toObject().value("sha256").toString();
    MS_REQUIRE(!sha.isEmpty());
    MS_CHECK(said.contains(sha));
    MS_CHECK(said.contains("ro-continuous.csv"));
    MS_CHECK(said.contains("MatterSense "));
    MS_CHECK(said.contains("iso-6892-1-2019"));
    // Nothing is to the standard before Phase 7 (results-v1 section 5).
    MS_CHECK(said.contains("Aligned with"));
    MS_CHECK(said.contains("Derived"));
    // The reported results, as the results document gives them.
    MS_CHECK(said.contains("Rm = "));
    MS_CHECK(said.contains("MPa"));
    // The data start right after the comments: a reader skipping "#" lines
    // finds the header first.
    MS_CHECK(!c.header.isEmpty() && c.header.first() == "strain");
}

MS_CASE(the_curve_csv_has_no_time_column_when_the_machine_gave_none)
{
    Session s;
    s.profile = "iso-6892-1-2019";
    MS_REQUIRE(s.openData(fixture("synthetic/ro-continuous.csv")).isEmpty());
    s.mapping.timeColumn.clear();
    s.specimen.shape = Specimen::Shape::GivenArea;
    s.specimen.area = 78.54e-6;
    s.specimen.gaugeLength = 50e-3;
    MS_REQUIRE(s.analyse());
    MS_REQUIRE(s.analysis()->imported.time.empty());
    const CsvCurve c = readCsv(curveCsv(*s.analysis()));
    // Absent, not present and empty: an empty column reads as a time that
    // was lost.
    MS_CHECK(c.header == QStringList({"strain", "stress_Pa", "force_N", "strain_percent", "stress_MPa"}));
    MS_CHECK(!c.rows.empty() && c.rows.front().size() == 5);
}

MS_CASE(a_sample_with_no_stress_or_strain_is_an_empty_cell_and_keeps_its_row)
{
    Session s = tension();
    MS_REQUIRE(s.analysis().has_value());
    Analysis a = *s.analysis();
    MS_REQUIRE(a.stress.size() > 10);
    a.stress[3] = NAN;
    a.strain[7] = INFINITY;
    const CsvCurve c = readCsv(curveCsv(a));
    // Rows stay one per sample, so row n is still sample n beside the
    // record's channels: dropped, every later row would shift.
    MS_REQUIRE(c.rows.size() == a.stress.size());
    MS_CHECK(c.rows[3][1].isEmpty() && c.rows[3][4].isEmpty());
    MS_CHECK(!c.rows[3][0].isEmpty());  // its strain was measured
    MS_CHECK(c.rows[7][0].isEmpty() && c.rows[7][3].isEmpty());
    // Never a zero, never "nan" or "inf" for a spreadsheet to misread.
    bool words = false;
    for (const QStringList &r : c.rows)
        for (const QString &cell : r)
            words = words || cell.contains("nan", Qt::CaseInsensitive)
                    || cell.contains("inf", Qt::CaseInsensitive);
    MS_CHECK(!words);
    MS_CHECK(c.rows[8][1].toDouble() == a.stress[8]);
}

// --- The CSV style, a preference (2026-12-16) -------------------------------

namespace {

// Read a curve CSV of a given style. Written for the test, not shared with
// MatterSense's importer, so the importer cannot agree with a wrong writer.
CsvCurve readCsvAs(const QString &text, QChar sep)
{
    CsvCurve c;
    for (const QString &l : text.split('\n', Qt::SkipEmptyParts)) {
        if (c.header.isEmpty() && l.startsWith("# "))
            c.comments << l.mid(2);
        else if (c.header.isEmpty())
            c.header = l.split(sep);
        else
            c.rows.push_back(l.split(sep, Qt::KeepEmptyParts));
    }
    return c;
}

double decimalComma(QString cell) { return cell.replace(',', '.').toDouble(); }

} // namespace

MS_CASE(the_curve_csv_in_the_european_style_has_semicolons_and_decimal_commas)
{
    Session s = tension();
    MS_REQUIRE(s.analysis().has_value());
    const Analysis &a = *s.analysis();
    const QString text = curveCsv(a, CsvFormat{';', ','});
    const CsvCurve c = readCsvAs(text, ';');
    MS_CHECK(c.header == QStringList({"strain", "stress_Pa", "force_N", "strain_percent",
                                      "stress_MPa", "t_source_s"}));
    MS_REQUIRE(c.rows.size() == a.stress.size());
    bool exact = true, noPoint = true, widths = true;
    for (std::size_t i = 0; i < c.rows.size(); ++i) {
        const QStringList &r = c.rows[i];
        widths = widths && r.size() == 6;
        if (r.size() != 6)
            continue;
        for (const QString &cell : r)
            noPoint = noPoint && !cell.contains('.');
        exact = exact && decimalComma(r[0]) == a.strain[i] && decimalComma(r[1]) == a.stress[i]
                && decimalComma(r[5]) == a.imported.time[i];
    }
    MS_CHECK(noPoint);
    MS_CHECK(exact);
    MS_REQUIRE(widths);
    MS_CHECK(c.rows[1][5] == "0,05");
    // The "# " lines hold no semicolon, so a spreadsheet keeps each one in a
    // single cell; and they say which style the file is in.
    MS_CHECK(!c.comments.join('\n').contains(';'));
    MS_CHECK(c.comments.join('\n').contains("semicolon between columns, comma for decimals"));
}

MS_CASE(the_curve_csv_with_tabs_keeps_the_decimal_mark_it_was_given)
{
    Session s = tension();
    MS_REQUIRE(s.analysis().has_value());
    const Analysis &a = *s.analysis();
    // Lopsided on purpose: a writer that swapped the two would put the
    // comma between columns here and pass a semicolon case.
    const CsvCurve comma = readCsvAs(curveCsv(a, CsvFormat{'\t', ','}), '\t');
    MS_REQUIRE(comma.rows.size() == a.stress.size() && comma.rows[1].size() == 6);
    MS_CHECK(comma.rows[1][5] == "0,05");
    MS_CHECK(decimalComma(comma.rows[1][1]) == a.stress[1]);
    const CsvCurve point = readCsvAs(curveCsv(a, CsvFormat{'\t', '.'}), '\t');
    MS_REQUIRE(point.rows.size() == a.stress.size() && point.rows[1].size() == 6);
    MS_CHECK(point.rows[1][5] == "0.05");
    MS_CHECK(point.rows[1][1].toDouble() == a.stress[1]);
}

MS_CASE(a_decimal_comma_between_comma_columns_is_refused_and_says_why)
{
    MS_CHECK(csvFormatProblem(CsvFormat{',', ','}).contains("comma"));
    MS_CHECK(!csvFormatProblem(CsvFormat{'|', '.'}).isEmpty());
    MS_CHECK(!csvFormatProblem(CsvFormat{';', ';'}).isEmpty());
    MS_CHECK(csvFormatProblem(CsvFormat{',', '.'}).isEmpty());
    MS_CHECK(csvFormatProblem(CsvFormat{';', ','}).isEmpty());
    MS_CHECK(csvFormatProblem(CsvFormat{'\t', ','}).isEmpty());
    Session s = tension();
    MS_REQUIRE(s.analysis().has_value());
    MS_CHECK(curveCsv(*s.analysis(), CsvFormat{',', ','}).isEmpty());
}

MS_CASE(each_csv_style_is_said_in_words)
{
    MS_CHECK(csvFormatInWords({',', '.'}) == "comma between columns, point for decimals");
    MS_CHECK(csvFormatInWords({';', ','}) == "semicolon between columns, comma for decimals");
    MS_CHECK(csvFormatInWords({'\t', '.'}) == "tab between columns, point for decimals");
    MS_CHECK(csvFormatInWords({'\t', ','}) == "tab between columns, comma for decimals");
}

int main() { return ms::test::run(); }
