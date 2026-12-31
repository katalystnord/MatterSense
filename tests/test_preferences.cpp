// Preferences: kept between sessions in one JSON file, never touching an
// analysis or a record. Every case points the file into a temporary folder;
// none touches the real one.

#include "core/Preferences.h"
#include "check.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

using namespace ms::core;

namespace {

void writeText(const QString &path, const QByteArray &bytes)
{
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(bytes);
}

} // namespace

MS_CASE(with_no_file_the_preferences_are_mattersenses_own)
{
    QTemporaryDir dir;
    setPreferencesPathForTesting(dir.filePath("preferences.json"));
    const LoadedPreferences l = loadPreferences();
    MS_CHECK(l.problem.isEmpty());
    MS_CHECK(l.preferences.csv.separator == ',');
    MS_CHECK(l.preferences.csv.decimal == '.');
}

MS_CASE(saved_preferences_are_read_back_by_the_next_session)
{
    QTemporaryDir dir;
    // In a folder that does not exist yet: the first save makes it.
    const QString path = dir.filePath("config/MatterSense/preferences.json");
    setPreferencesPathForTesting(path);
    Preferences p;
    p.csv = {';', ','};
    MS_REQUIRE(savePreferences(p).isEmpty());
    MS_REQUIRE(QFile::exists(path));
    const LoadedPreferences l = loadPreferences();
    MS_CHECK(l.problem.isEmpty());
    MS_CHECK(l.preferences.csv.separator == ';');
    MS_CHECK(l.preferences.csv.decimal == ',');
    // Written in words, so the file can be read and edited by hand.
    QFile f(path);
    MS_REQUIRE(f.open(QIODevice::ReadOnly));
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    MS_CHECK(o.value("format").toString() == "mattersense-preferences");
    MS_CHECK(o.value("csv").toObject().value("separator").toString() == "semicolon");
    MS_CHECK(o.value("csv").toObject().value("decimal").toString() == "comma");
    f.close();  // Windows does not replace a file somebody has open
    // A tab, the other separator, the same way.
    p.csv = {'\t', '.'};
    MS_REQUIRE(savePreferences(p).isEmpty());
    MS_CHECK(loadPreferences().preferences.csv.separator == '\t');
}

// The program was TenSense until 2026-12-31: what was chosen there still holds,
// until something is chosen here. The old file is read, never changed.
MS_CASE(preferences_chosen_in_tensense_are_kept_after_the_rename)
{
    QTemporaryDir dir;
    const QString path = dir.filePath("config/MatterSense/preferences.json");
    const QString old = dir.filePath("config/TenSense/preferences.json");
    setPreferencesPathForTesting(path);
    MS_REQUIRE(QDir().mkpath(dir.filePath("config/TenSense")));
    const QByteArray written = R"({"format": "tensense-preferences", "version": 1,
                                   "csv": {"separator": "semicolon", "decimal": "comma"}})";
    writeText(old, written);
    LoadedPreferences l = loadPreferences();
    MS_CHECK(l.problem.isEmpty());
    MS_CHECK(l.preferences.csv.separator == ';');
    MS_CHECK(l.preferences.csv.decimal == ',');
    MS_REQUIRE(savePreferences(Preferences{}).isEmpty());
    l = loadPreferences();
    MS_CHECK(l.preferences.csv.separator == ',');
    QFile f(old);
    MS_REQUIRE(f.open(QIODevice::ReadOnly));
    MS_CHECK(f.readAll() == written);
}

MS_CASE(a_damaged_preferences_file_is_said_and_not_used)
{
    QTemporaryDir dir;
    const QString path = dir.filePath("preferences.json");
    setPreferencesPathForTesting(path);
    writeText(path, "{ not json");
    const LoadedPreferences l = loadPreferences();
    MS_CHECK(l.problem.contains(path));
    MS_CHECK(l.preferences == Preferences{});
}

MS_CASE(a_preferences_file_from_a_newer_mattersense_is_said_and_not_used)
{
    QTemporaryDir dir;
    const QString path = dir.filePath("preferences.json");
    setPreferencesPathForTesting(path);
    writeText(path, R"({"format": "mattersense-preferences", "version": 2,
                        "csv": {"separator": "semicolon", "decimal": "comma"}})");
    const LoadedPreferences l = loadPreferences();
    MS_CHECK(l.problem.contains("newer"));
    MS_CHECK(l.preferences == Preferences{});
}

MS_CASE(a_comma_for_both_written_by_hand_is_refused_not_used)
{
    QTemporaryDir dir;
    const QString path = dir.filePath("preferences.json");
    setPreferencesPathForTesting(path);
    writeText(path, R"({"format": "mattersense-preferences", "version": 1,
                        "csv": {"separator": "comma", "decimal": "comma"}})");
    const LoadedPreferences l = loadPreferences();
    MS_CHECK(!l.problem.isEmpty());
    MS_CHECK(l.preferences == Preferences{});
    // A word MatterSense does not know is refused the same way.
    writeText(path, R"({"format": "mattersense-preferences", "version": 1,
                        "csv": {"separator": "pipe", "decimal": "point"}})");
    MS_CHECK(loadPreferences().problem.contains("pipe"));
}

MS_CASE(saving_a_refused_style_writes_nothing_and_says_why)
{
    QTemporaryDir dir;
    const QString path = dir.filePath("preferences.json");
    setPreferencesPathForTesting(path);
    Preferences p;
    p.csv = {',', ','};
    MS_CHECK(!savePreferences(p).isEmpty());
    MS_CHECK(!QFile::exists(path));
}

MS_CASE(the_real_preferences_file_is_in_the_users_configuration_folder)
{
    setPreferencesPathForTesting({});
    const QString path = preferencesPath();
    MS_CHECK(path.endsWith("/preferences.json"));
    MS_CHECK(path.contains("MatterSense", Qt::CaseInsensitive));
    // Only asked, never written: no case writes the real file.
}

int main() { return ms::test::run(); }
