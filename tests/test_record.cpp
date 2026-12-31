// The test record (docs/specs/test-record-v1.md): written from an imported
// file, opened again, and checked for what changed since.
//
// The inputs are committed fixtures read by the importer; what is checked
// is that nothing is lost, converted or invented between writing and
// reading, and that every file is accounted for by its hash.

#include "core/Import.h"
#include "core/Profile.h"
#include "core/Record.h"
#include "core/Results.h"
#include "core/Specimen.h"
#include "check.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>

#include <cmath>

using namespace ms::core;

#ifndef MS_FIXTURES
#error "MS_FIXTURES must point at tests/fixtures"
#endif

namespace {

QString fixture(const char *rel) { return QString(MS_FIXTURES) + "/" + rel; }

QByteArray bytesOf(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QByteArray sha(const QByteArray &b)
{
    return QCryptographicHash::hash(b, QCryptographicHash::Sha256).toHex();
}

QJsonObject jsonOf(const QString &path)
{
    return QJsonDocument::fromJson(bytesOf(path)).object();
}

struct Written {
    QTemporaryDir tmp;
    QString dir;
    Table table;
    TensionImport imp;
    Specimen specimen;
    Profile profile;
    QString error;
};

// The synthetic Ramberg-Osgood curve, a round bar of 10 mm and Le 50 mm.
// Area pi x 25 mm2, not the fixture's 78.54, so the record's area visibly
// comes from the specimen and not from anything the file says.
std::unique_ptr<Written> writeSynthetic(const char *file = "synthetic/ro-continuous.csv",
                                        bool percent = false, bool noTime = false)
{
    auto w = std::make_unique<Written>();
    w->dir = w->tmp.path() + "/S-01";
    w->table = *readTable(fixture(file)).table;
    w->specimen.id = "S-01";
    w->specimen.material = "synthetic";
    if (percent) {
        w->specimen.shape = Specimen::Shape::GivenArea;
        w->specimen.area = 120.6e-6;
    } else {
        w->specimen.shape = Specimen::Shape::Round;
        w->specimen.diameter = 10e-3;
        w->specimen.gaugeLength = 50e-3;
    }
    TensionMapping m;
    m.area = crossSection(w->specimen).area;
    m.gaugeLength = w->specimen.gaugeLength;
    m.noTime = noTime;
    w->imp = toTension(w->table, m);
    w->profile = *loadProfile("iso-6892-1-2019").profile;
    const auto result = ms::analysis::analyseTension(w->imp.input, w->profile.method);
    const QJsonObject doc = resultsJson(w->profile, result,
                                        {w->table.path, QString::fromLatin1(w->table.sha256),
                                         w->imp.forceColumn, w->imp.extensionColumn, w->imp.notes},
                                        QDateTime::currentDateTimeUtc());
    w->error = writeRecord(w->dir, w->table, w->imp, w->specimen, w->profile, doc);
    return w;
}

} // namespace

MS_CASE(a_written_record_has_the_layout_of_the_spec)
{
    const auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    for (const char *f : {"manifest.msrec", "test.json", "channels/force.csv",
                          "channels/extension.csv", "source/ro-continuous.csv",
                          "results/results.json", "results/results.csv"})
        if (!QFile::exists(w->dir + "/" + f))
            ms::test::fail(__FILE__, __LINE__, std::string("missing ") + f);
}

MS_CASE(the_source_file_is_kept_byte_for_byte)
{
    const auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    MS_CHECK(bytesOf(w->dir + "/source/ro-continuous.csv")
             == bytesOf(fixture("synthetic/ro-continuous.csv")));
}

MS_CASE(the_manifest_lists_every_file_with_its_hash_and_role)
{
    const auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    const QJsonObject man = jsonOf(w->dir + "/manifest.msrec");
    MS_CHECK(man.value("format").toString() == "mattersense-record");
    MS_CHECK(man.value("version").toString().startsWith("1."));
    MS_CHECK(man.value("application").toObject().value("name").toString() == "MatterSense");
    QStringList listed;
    for (const QJsonValue &v : man.value("files").toArray()) {
        const QJsonObject f = v.toObject();
        const QString path = f.value("path").toString();
        listed << path;
        MS_CHECK(f.value("sha256").toString().toLatin1() == sha(bytesOf(w->dir + "/" + path)));
        MS_CHECK(!f.value("role").toString().isEmpty());
    }
    listed.sort();
    MS_CHECK(listed == QStringList({"channels/extension.csv", "channels/force.csv",
                                    "results/results.csv", "results/results.json",
                                    "source/ro-continuous.csv", "test.json"}));
}

MS_CASE(channels_hold_the_raw_value_and_the_si_value_per_sample)
{
    const auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    const QStringList lines = QString::fromUtf8(bytesOf(w->dir + "/channels/force.csv"))
                                  .split('\n', Qt::SkipEmptyParts);
    MS_CHECK(lines.value(0) == "t_device_s,t_host_s,raw,force_N,t_source_s");
    MS_CHECK(lines.size() == int(w->table.columns[0].size()) + 1);
    // Row 3 of the fixture: 0.117810000 kN.
    const QStringList cells = lines.value(4).split(',');
    MS_REQUIRE(cells.size() == 5);
    MS_NEAR(cells[2].toDouble(), 0.11781, 1e-12);
    MS_NEAR(cells[3].toDouble(), 117.81, 1e-9);
    // An imported file has no host arrival times: empty, not invented.
    MS_CHECK(cells[0].isEmpty());
    MS_CHECK(cells[1].isEmpty());
}

MS_CASE(test_json_describes_specimen_profile_and_where_each_channel_came_from)
{
    const auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    const QJsonObject t = jsonOf(w->dir + "/test.json");
    MS_CHECK(t.value("mode").toString() == "tension");
    MS_CHECK(t.value("specimen").toObject().value("id").toString() == "S-01");
    const QJsonObject p = t.value("profile").toObject();
    MS_CHECK(p.value("id").toString() == "iso-6892-1-2019");
    MS_CHECK(p.value("sha256").toString().toLatin1() == w->profile.sha256);
    const QJsonObject force = t.value("channels").toObject().value("force").toObject();
    MS_CHECK(force.value("quantity").toString() == "force");
    MS_CHECK(force.value("kind").toString() == "measured");
    const QJsonObject src = force.value("source").toObject();
    MS_CHECK(src.value("file").toString() == "source/ro-continuous.csv");
    MS_CHECK(src.value("column").toString() == "force_kN");
    MS_CHECK(src.value("unit").toString() == "kN");
}

MS_CASE(results_in_a_record_name_the_record_files_they_used)
{
    const auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    const QJsonObject r = jsonOf(w->dir + "/results/results.json");
    MS_CHECK(r.value("source").toObject().value("path").toString() == "source/ro-continuous.csv");
    QStringList used;
    for (const QJsonValue &v : r.value("record").toObject().value("inputs").toArray()) {
        const QJsonObject f = v.toObject();
        used << f.value("path").toString();
        MS_CHECK(f.value("sha256").toString().toLatin1()
                 == sha(bytesOf(w->dir + "/" + f.value("path").toString())));
    }
    used.sort();
    MS_CHECK(used == QStringList({"channels/extension.csv", "channels/force.csv", "test.json"}));
}

MS_CASE(an_opened_record_gives_back_exactly_what_was_written)
{
    const auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    const OpenedRecord o = openRecord(w->dir);
    MS_REQUIRE(o.error.isEmpty());
    MS_CHECK(o.problems.isEmpty());
    MS_CHECK(o.unlisted.isEmpty());
    MS_CHECK(o.specimen.id == "S-01");
    MS_CHECK(o.specimen.diameter == w->specimen.diameter);
    MS_CHECK(o.profileId == "iso-6892-1-2019");
    MS_CHECK(o.profileSha256 == w->profile.sha256);
    MS_CHECK(o.forceColumn == "force_kN");
    MS_CHECK(o.input.area == w->imp.input.area);
    MS_CHECK(o.input.gaugeLength == w->imp.input.gaugeLength);
    MS_REQUIRE(o.input.force.size() == w->imp.input.force.size());
    bool same = true;
    for (std::size_t i = 0; i < o.input.force.size(); ++i)
        same = same && o.input.force[i] == w->imp.input.force[i]
               && o.input.extension[i] == w->imp.input.extension[i];
    MS_CHECK(same);  // bit for bit, not "close"
    MS_CHECK(o.results.value("format").toString() == "tensense-results");
}

MS_CASE(a_percent_strain_channel_is_a_strain_and_an_empty_cell_stays_empty)
{
    const auto w = writeSynthetic("import/decimal-comma.csv", true);
    MS_REQUIRE(w->error.isEmpty());
    const QStringList lines = QString::fromUtf8(bytesOf(w->dir + "/channels/strain.csv"))
                                  .split('\n', Qt::SkipEmptyParts);
    MS_CHECK(lines.value(0) == "t_device_s,t_host_s,raw,strain_1,t_source_s");
    // The extensometer's empty cell stays empty; the machine's time beside it
    // (0,3 s in the file) is still there.
    MS_CHECK(lines.value(4) == ",,,,0.29999999999999999");
    const OpenedRecord o = openRecord(w->dir);
    MS_REQUIRE(o.error.isEmpty());
    MS_CHECK(o.input.gaugeLength == 1.0);
    MS_NEAR(o.input.extension[2], 0.0007, 1e-15);
    MS_CHECK(std::isnan(o.input.extension[3]));
}

// --- The machine's own time (test record spec, section 4: t_source_s) --------
// Negative check (2026-12-16): before the record wrote t_source_s these cases
// did not build (OpenedRecord had no time), and the two header checks above
// still expected four columns. Not caught here: a record whose test.json
// names a time column its channels lack is refused, not opened without it.

MS_CASE(an_imported_time_column_reaches_every_channel_as_t_source_s)
{
    // The synthetic fixture's time_s: 0.0500 s on its second row, 0.1500 on
    // its fourth (read from the file, not from MatterSense).
    const auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    for (const char *ch : {"/channels/force.csv", "/channels/extension.csv"}) {
        const QStringList lines =
            QString::fromUtf8(bytesOf(w->dir + ch)).split('\n', Qt::SkipEmptyParts);
        MS_REQUIRE(lines.size() > 4);
        MS_CHECK(lines.value(0).endsWith(",t_source_s"));
        MS_NEAR(lines.value(2).split(',').value(4).toDouble(), 0.05, 1e-15);
        MS_NEAR(lines.value(4).split(',').value(4).toDouble(), 0.15, 1e-15);
        // Still no device or host time: the machine's clock is its own
        // column, never passed off as one MatterSense vouches for.
        MS_CHECK(lines.value(4).split(',').value(0).isEmpty());
    }
}

MS_CASE(test_json_says_each_channels_time_is_the_machines_and_from_which_column)
{
    const auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    const QJsonObject channels = jsonOf(w->dir + "/test.json").value("channels").toObject();
    for (const char *id : {"force", "extension"}) {
        const QJsonObject c = channels.value(id).toObject();
        MS_CHECK(c.value("timestamps").toString() == "source");
        const QJsonObject src = c.value("source").toObject();
        MS_CHECK(src.value("time_column").toString() == "time_s");
        MS_CHECK(src.value("time_unit").toString() == "s");
    }
}

MS_CASE(an_opened_record_gives_back_the_machines_time)
{
    const auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    const OpenedRecord o = openRecord(w->dir);
    MS_REQUIRE(o.error.isEmpty());
    MS_CHECK(o.timeColumn == "time_s");
    MS_REQUIRE(o.sourceTime.size() == w->imp.time.size());
    bool same = true;
    for (std::size_t i = 0; i < o.sourceTime.size(); ++i)
        same = same && o.sourceTime[i] == w->imp.time[i];
    MS_CHECK(same);  // bit for bit
}

MS_CASE(a_record_with_no_time_writes_t_source_s_empty_and_timestamps_none)
{
    const auto w = writeSynthetic("synthetic/ro-continuous.csv", false, true);
    MS_REQUIRE(w->error.isEmpty());
    const QStringList lines = QString::fromUtf8(bytesOf(w->dir + "/channels/force.csv"))
                                  .split('\n', Qt::SkipEmptyParts);
    MS_CHECK(lines.value(0) == "t_device_s,t_host_s,raw,force_N,t_source_s");
    MS_CHECK(lines.value(4).endsWith(','));
    const QJsonObject force =
        jsonOf(w->dir + "/test.json").value("channels").toObject().value("force").toObject();
    MS_CHECK(force.value("timestamps").toString() == "none");
    MS_CHECK(!force.value("source").toObject().contains("time_column"));
    const OpenedRecord o = openRecord(w->dir);
    MS_REQUIRE(o.error.isEmpty());
    MS_CHECK(o.timeColumn.isEmpty());
    MS_CHECK(o.sourceTime.empty());
}

MS_CASE(a_record_written_before_t_source_s_existed_opens_with_no_machine_time)
{
    // Release 0.3's channels had four columns and its test.json no time.
    // Made from a new record by taking both off and listing the files' new
    // hashes, as an old record's manifest would.
    const auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    for (const char *rel : {"channels/force.csv", "channels/extension.csv", "test.json"}) {
        QByteArray old;
        if (QString(rel) == "test.json") {
            QJsonObject test = jsonOf(w->dir + "/test.json");
            QJsonObject channels = test.value("channels").toObject();
            for (const QString &id : channels.keys()) {
                QJsonObject c = channels.value(id).toObject();
                QJsonObject src = c.value("source").toObject();
                src.remove("time_column");
                src.remove("time_unit");
                c["source"] = src;
                c["timestamps"] = "none";
                channels[id] = c;
            }
            test["channels"] = channels;
            old = QJsonDocument(test).toJson();
        } else {
            QStringList lines = QString::fromUtf8(bytesOf(w->dir + "/" + rel)).split('\n');
            for (QString &l : lines)
                if (!l.isEmpty())
                    l = l.section(',', 0, 3);
            old = lines.join('\n').toUtf8();
        }
        QFile f(w->dir + "/" + rel);
        MS_REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(old);
        f.close();
        QJsonObject man = jsonOf(w->dir + "/manifest.msrec");
        QJsonArray files = man.value("files").toArray();
        for (int i = 0; i < files.size(); ++i) {
            QJsonObject e = files[i].toObject();
            if (e.value("path").toString() == rel) {
                e["sha256"] = QString::fromLatin1(sha(old));
                files[i] = e;
            }
        }
        man["files"] = files;
        QFile m(w->dir + "/manifest.msrec");
        MS_REQUIRE(m.open(QIODevice::WriteOnly | QIODevice::Truncate));
        m.write(QJsonDocument(man).toJson());
        m.close();
    }
    const OpenedRecord o = openRecord(w->dir);
    MS_REQUIRE(o.error.isEmpty());
    MS_REQUIRE(o.input.force.size() == w->imp.input.force.size());
    MS_CHECK(o.sourceTime.empty());
}

MS_CASE(a_changed_file_is_reported_by_name)
{
    const auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    QFile f(w->dir + "/channels/force.csv");
    MS_REQUIRE(f.open(QIODevice::Append));
    f.write("1,2,3,4\n");
    f.close();
    const OpenedRecord o = openRecord(w->dir);
    MS_CHECK(!o.problems.filter("channels/force.csv").isEmpty());
}

MS_CASE(a_missing_file_is_reported_by_name)
{
    const auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    QFile::remove(w->dir + "/results/results.csv");
    const OpenedRecord o = openRecord(w->dir);
    MS_CHECK(!o.problems.filter("results/results.csv").isEmpty());
}

MS_CASE(another_tools_files_are_listed_never_adopted_silently)
{
    const auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    QDir().mkpath(w->dir + "/analyses/fit-r");
    QFile f(w->dir + "/analyses/fit-r/fit.R");
    MS_REQUIRE(f.open(QIODevice::WriteOnly));
    f.write("fit <- lm(y ~ x)\n");
    f.close();
    const QByteArray manifestBefore = bytesOf(w->dir + "/manifest.msrec");

    OpenedRecord o = openRecord(w->dir);
    MS_CHECK(o.unlisted == QStringList({"analyses/fit-r/fit.R"}));
    MS_CHECK(bytesOf(w->dir + "/manifest.msrec") == manifestBefore);  // opening changes nothing

    MS_CHECK(addUnlistedFiles(w->dir).isEmpty());
    o = openRecord(w->dir);
    MS_CHECK(o.unlisted.isEmpty());
    MS_CHECK(o.problems.isEmpty());
    bool found = false;
    for (const QJsonValue &v : jsonOf(w->dir + "/manifest.msrec").value("files").toArray())
        if (v.toObject().value("path").toString() == "analyses/fit-r/fit.R")
            found = v.toObject().value("role").toString() == "analysis";
    MS_CHECK(found);
}

MS_CASE(a_record_of_an_unknown_major_version_is_refused_with_the_version)
{
    const auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    QJsonObject man = jsonOf(w->dir + "/manifest.msrec");
    man["version"] = "2.0";
    QFile f(w->dir + "/manifest.msrec");
    MS_REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(QJsonDocument(man).toJson());
    f.close();
    const OpenedRecord o = openRecord(w->dir);
    MS_CHECK(o.error.contains("2.0"));
}

// Renamed from TenForge on 2026-11-15: records written before that say
// "tenforge-record" and must still open.
MS_CASE(a_record_written_under_the_old_name_tenforge_still_opens)
{
    const auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    QJsonObject man = jsonOf(w->dir + "/manifest.msrec");
    man["format"] = "tenforge-record";
    QFile f(w->dir + "/manifest.msrec");
    MS_REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(QJsonDocument(man).toJson());
    f.close();
    const OpenedRecord o = openRecord(w->dir);
    MS_CHECK(o.error.isEmpty());
}

// Records saved before the rename hold manifest.tfrec, not manifest.msrec,
// and say "tenforge-record": they open, and files added to them go into
// that manifest rather than a second one.
MS_CASE(a_record_saved_before_the_rename_with_manifest_tfrec_still_opens)
{
    const auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    QJsonObject man = jsonOf(w->dir + "/manifest.msrec");
    man["format"] = "tenforge-record";
    MS_REQUIRE(QFile::remove(w->dir + "/manifest.msrec"));
    QFile f(w->dir + "/manifest.tfrec");
    MS_REQUIRE(f.open(QIODevice::WriteOnly));
    f.write(QJsonDocument(man).toJson());
    f.close();
    OpenedRecord o = openRecord(w->dir);
    MS_CHECK(o.error.isEmpty());
    MS_CHECK(o.unlisted.isEmpty());
    MS_CHECK(o.problems.isEmpty());

    QFile extra(w->dir + "/notes.txt");
    MS_REQUIRE(extra.open(QIODevice::WriteOnly));
    extra.write("note\n");
    extra.close();
    MS_CHECK(addUnlistedFiles(w->dir).isEmpty());
    MS_CHECK(!QFile::exists(w->dir + "/manifest.msrec"));
    o = openRecord(w->dir);
    MS_CHECK(o.error.isEmpty());
    MS_CHECK(o.unlisted.isEmpty());
}

// Renamed from TenSense on 2026-12-31: manifest.tsrec, "tensense-record".
MS_CASE(a_record_saved_by_tensense_still_opens_and_keeps_its_own_manifest)
{
    const auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    QJsonObject man = jsonOf(w->dir + "/manifest.msrec");
    man["format"] = "tensense-record";
    MS_REQUIRE(QFile::remove(w->dir + "/manifest.msrec"));
    QFile f(w->dir + "/manifest.tsrec");
    MS_REQUIRE(f.open(QIODevice::WriteOnly));
    f.write(QJsonDocument(man).toJson());
    f.close();
    OpenedRecord o = openRecord(w->dir);
    MS_CHECK(o.error.isEmpty());
    MS_CHECK(o.unlisted.isEmpty());
    MS_CHECK(o.problems.isEmpty());

    QFile extra(w->dir + "/notes.txt");
    MS_REQUIRE(extra.open(QIODevice::WriteOnly));
    extra.write("note\n");
    extra.close();
    MS_CHECK(addUnlistedFiles(w->dir).isEmpty());
    MS_CHECK(!QFile::exists(w->dir + "/manifest.msrec"));
    o = openRecord(w->dir);
    MS_CHECK(o.error.isEmpty());
    MS_CHECK(o.unlisted.isEmpty());
}

MS_CASE(a_manifest_of_another_format_is_still_refused)
{
    const auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    QJsonObject man = jsonOf(w->dir + "/manifest.msrec");
    man["format"] = "someone-elses-record";
    QFile f(w->dir + "/manifest.msrec");
    MS_REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(QJsonDocument(man).toJson());
    f.close();
    const OpenedRecord o = openRecord(w->dir);
    MS_CHECK(o.error.contains("is not a MatterSense record manifest"));
}

MS_CASE(a_record_is_never_written_over_an_existing_folder_with_files)
{
    const auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    const QJsonObject doc = jsonOf(w->dir + "/results/results.json");
    const QString again = writeRecord(w->dir, w->table, w->imp, w->specimen, w->profile, doc);
    MS_CHECK(!again.isEmpty());
}

MS_CASE(a_specimen_that_disagrees_with_the_analysed_area_is_refused)
{
    auto w = writeSynthetic();
    MS_REQUIRE(w->error.isEmpty());
    Specimen other = w->specimen;
    other.diameter = 12e-3;
    const QString err = writeRecord(w->tmp.path() + "/other", w->table, w->imp, other, w->profile,
                                    jsonOf(w->dir + "/results/results.json"));
    MS_CHECK(err.contains("area"));
}

int main() { return ms::test::run(); }
