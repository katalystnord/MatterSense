#include "core/Preferences.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace ms::core {

namespace {

QString &testPath()
{
    static QString path;
    return path;
}

// Where TenSense, this program's name until 2026-12-31, kept the same file.
QString oldPreferencesPath(const QString &path)
{
    const QDir folder = QFileInfo(path).absoluteDir();
    return folder.dirName() == "MatterSense"
               ? QDir::cleanPath(folder.filePath("../TenSense/preferences.json"))
               : QString();
}

constexpr int kVersion = 1;

QString separatorWord(QChar c)
{
    return c == ',' ? "comma" : c == ';' ? "semicolon" : c == '\t' ? "tab" : QString();
}

QString decimalWord(QChar c) { return c == '.' ? "point" : c == ',' ? "comma" : QString(); }

} // namespace

QString csvFormatProblem(const CsvFormat &f)
{
    if (separatorWord(f.separator).isEmpty())
        return "MatterSense writes a comma, a semicolon or a tab between columns";
    if (decimalWord(f.decimal).isEmpty())
        return "MatterSense writes a point or a comma for decimals";
    if (f.separator == f.decimal)
        return "a comma for decimals needs a semicolon or a tab between columns: with a comma "
               "for both, 1,5 reads as two cells";
    return {};
}

QString csvFormatInWords(const CsvFormat &f)
{
    return separatorWord(f.separator) + " between columns, " + decimalWord(f.decimal)
           + " for decimals";
}

QString preferencesPath()
{
    if (!testPath().isEmpty())
        return testPath();
    // ~/.config/MatterSense on Linux; the platform's own place elsewhere. Named
    // here rather than taken from the application's name, so the window and
    // a test of this function agree.
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
           + "/MatterSense/preferences.json";
}

void setPreferencesPathForTesting(const QString &path) { testPath() = path; }

LoadedPreferences loadPreferences()
{
    LoadedPreferences out;
    QString path = preferencesPath();
    if (!QFile::exists(path))
        path = oldPreferencesPath(path);
    if (path.isEmpty() || !QFile::exists(path))
        return out;
    QFile f(path);
    const auto refuse = [&](const QString &why) {
        out.problem = "The preferences in " + path + " are not used: " + why
                      + ". MatterSense's own are in force until you choose again in File > Options.";
        return out;
    };
    if (!f.open(QIODevice::ReadOnly))
        return refuse("the file cannot be read");
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return refuse("it is not a JSON object (" + err.errorString() + ")");
    const QJsonObject o = doc.object();
    const QString format = o.value("format").toString();
    if (format != "mattersense-preferences" && format != "tensense-preferences")
        return refuse("it is not a MatterSense preferences file");
    const int version = o.value("version").toInt(0);
    if (version > kVersion)
        return refuse(QString("it was written by a newer MatterSense (version %1; this one reads %2)")
                          .arg(version)
                          .arg(kVersion));
    if (version < 1)
        return refuse("it states no version");

    Preferences p;
    const QJsonObject csv = o.value("csv").toObject();
    if (!csv.isEmpty()) {
        const QString sep = csv.value("separator").toString("comma");
        const QString dec = csv.value("decimal").toString("point");
        const QChar s = sep == "comma" ? QChar(',') : sep == "semicolon" ? QChar(';')
                        : sep == "tab"   ? QChar('\t')
                                         : QChar();
        const QChar d = dec == "point" ? QChar('.') : dec == "comma" ? QChar(',') : QChar();
        if (s.isNull())
            return refuse("\"" + sep + "\" is not a column separator MatterSense writes");
        if (d.isNull())
            return refuse("\"" + dec + "\" is not a decimal mark MatterSense writes");
        p.csv = {s, d};
        if (const QString why = csvFormatProblem(p.csv); !why.isEmpty())
            return refuse(why);
    }
    out.preferences = p;
    return out;
}

QString savePreferences(const Preferences &p)
{
    if (const QString why = csvFormatProblem(p.csv); !why.isEmpty())
        return why;
    const QString path = preferencesPath();
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return "cannot make the folder " + QFileInfo(path).absolutePath();
    const QJsonObject o{{"format", "mattersense-preferences"},
                        {"version", kVersion},
                        {"csv", QJsonObject{{"separator", separatorWord(p.csv.separator)},
                                            {"decimal", decimalWord(p.csv.decimal)}}}};
    QSaveFile f(path);  // all or nothing: a half-written file is never left
    if (!f.open(QIODevice::WriteOnly))
        return "cannot write " + path;
    f.write(QJsonDocument(o).toJson());
    if (!f.commit())
        return "cannot write " + path;
    return {};
}

} // namespace ms::core
