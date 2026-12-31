#include "core/Dmta.h"

#include "core/ApplicationInfo.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringDecoder>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ms::core {

namespace {

using ms::analysis::Reading;

QString decoded(QByteArray b)
{
    if (b.startsWith("\xEF\xBB\xBF"))
        b.remove(0, 3);
    if (b.startsWith("\xFF\xFE") || b.startsWith("\xFE\xFF")) {
        QStringDecoder utf16(QStringDecoder::Utf16);
        return utf16(b);
    }
    QStringDecoder utf8(QStringDecoder::Utf8);
    const QString s = utf8(b);
    return utf8.hasError() ? QString::fromLatin1(b) : s;
}

// Cells of a line. A quote opens a quoted cell only at its start: E" is a
// column's name. A null separator: runs of spaces.
QStringList cells(const QString &line, QChar sep)
{
    if (sep.isNull())
        return line.simplified().split(' ', Qt::SkipEmptyParts);
    QStringList out;
    QString cur;
    bool quoted = false, start = true;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line[i];
        if (quoted) {
            if (c == '"' && i + 1 < line.size() && line[i + 1] == '"') {
                cur += c;
                ++i;
            } else if (c == '"') {
                quoted = false;
            } else {
                cur += c;
            }
        } else if (c == '"' && start && line.indexOf('"', i + 1) > 0) {
            quoted = true;
            start = false;
        } else if (c == sep) {
            out << cur.trimmed();
            cur.clear();
            start = true;
        } else {
            cur += c;
            start = start && c.isSpace();
        }
    }
    out << cur.trimmed();
    return out;
}

enum class Role { Other, Temperature, Frequency, Storage, Loss, Tan };

struct Column {
    Role role = Role::Other;
    QString unit;
    bool shear = false;
};

double pressure(QString u)
{
    u.remove(' ').replace(QChar(0x00b2), "2").remove('^');
    if (u == "Pa" || u == "N/m2")
        return 1;
    if (u == "kPa")
        return 1e3;
    if (u.compare("MPa", Qt::CaseInsensitive) == 0 || u == "N/mm2")
        return 1e6;
    if (u.compare("GPa", Qt::CaseInsensitive) == 0)
        return 1e9;
    if (u == "psi")
        return 6894.757293168;
    if (u == "dyn/cm2" || u == "dyne/cm2")
        return 0.1;
    return 0;
}

QChar temperatureUnit(QString u)
{
    u.remove(' ').remove(QChar(0x00b0)).remove("deg", Qt::CaseInsensitive);
    if (u == "C" || u == QString(QChar(0x2103)) || u == QString(QChar(0x2103)).normalized(QString::NormalizationForm_KC))
        return 'C';
    return u == "K" ? QChar('K') : u == "F" ? QChar('F') : QChar();
}

double toCelsius(double t, QChar unit)
{
    return unit == 'K' ? t - 273.15 : unit == 'F' ? (t - 32) / 1.8 : t;
}

// Hz per unit.
double frequencyFactor(QString u)
{
    u = u.remove(' ').toLower();
    if (u == "hz" || u == "1/s")
        return 1;
    return u == "rad/s" || u == "rad/sec" || u == "1/rad" ? 1 / (2 * std::numbers::pi) : 0;
}

bool isUnit(const QString &u)
{
    return pressure(u) > 0 || !temperatureUnit(u).isNull() || frequencyFactor(u) > 0;
}

Column column(QString name)
{
    Column c;
    static const QRegularExpression bracket(R"([\(\[]\s*([^\)\]]*?)\s*[\)\]])");
    if (const auto m = bracket.match(name); m.hasMatch() && m.captured(1) != "delta" && m.captured(1) != QString(QChar(0x03b4))) {
        c.unit = m.captured(1);
        name.remove(m.capturedStart(), m.capturedLength());
    } else if (const int us = name.lastIndexOf('_'); us > 0 && isUnit(name.mid(us + 1))) {
        c.unit = name.mid(us + 1);
        name.truncate(us);
    }
    name.replace(QChar(0x2032), '\'').replace(QChar(0x2019), '\'').replace(QChar(0x2033), '"').replace("''", "\"");
    QString n = name.toLower();
    n.remove(QRegularExpression(R"([\s_\(\)\[\]\.])"));
    static const QRegularExpression no("log|reduced|shift|complex|program|set|target|corrected|step|\\*");
    if (no.match(n).hasMatch())
        return c;
    c.shear = n.startsWith("shear") || n.startsWith("g'") || n.startsWith("g\"") || n.endsWith("g'") || n.endsWith("g\"");
    if (n.isEmpty())
        c.role = !temperatureUnit(c.unit).isNull() ? Role::Temperature : c.unit == "1" ? Role::Tan : Role::Other;
    else if (n.contains("storagemodulus") || n == "e'" || n == "g'" || n.contains("speichermodul"))
        c.role = Role::Storage;
    else if (n.contains("lossmodulus") || n == "e\"" || n == "g\"" || n.contains("verlustmodul"))
        c.role = Role::Loss;
    else if (n.startsWith("tan") || n.contains("dampingfactor") || n.contains("lossfactor") || n.contains("verlustfaktor")
             || n.endsWith("tandelta"))
        c.role = Role::Tan;
    else if (n.contains("temp") || n == "ts" || n == "t/" || (n == "t" && !temperatureUnit(c.unit).isNull()))
        c.role = Role::Temperature;
    else if (n.contains("freq") || n == "f")
        c.role = Role::Frequency;
    return c;
}

struct Block {
    QString name;
    int temperature = -1, frequency = -1, storage = -1, loss = -1, tan = -1;
    QString temperatureUnit, frequencyUnit, storageUnit, lossUnit;
    bool shear = false;
    bool complete() const { return temperature >= 0 && storage >= 0 && (loss >= 0 || tan >= 0); }
};

// The samples side by side in a header row: each has its own temperature.
std::vector<Block> blocks(const QStringList &names)
{
    std::vector<Block> out;
    const auto fill = [](int &slot, int i) {
        if (slot >= 0)
            return false;
        slot = i;
        return true;
    };
    for (int i = 0; i < names.size(); ++i) {
        const Column c = column(names[i]);
        if (c.role == Role::Other)
            continue;
        if (out.empty() || (c.role == Role::Temperature && out.back().temperature >= 0 && out.back().storage >= 0))
            out.push_back({});
        Block &b = out.back();
        switch (c.role) {
        case Role::Temperature:
            if (fill(b.temperature, i))
                b.temperatureUnit = c.unit;
            break;
        case Role::Frequency:
            if (fill(b.frequency, i))
                b.frequencyUnit = c.unit;
            break;
        case Role::Storage:
            if (fill(b.storage, i)) {
                b.storageUnit = c.unit;
                b.shear = c.shear;
            }
            break;
        case Role::Loss:
            if (fill(b.loss, i))
                b.lossUnit = c.unit;
            break;
        case Role::Tan:
            fill(b.tan, i);
            break;
        case Role::Other:
            break;
        }
    }
    std::erase_if(out, [](const Block &b) { return !b.complete(); });
    return out;
}

std::optional<double> numeric(QString s, bool comma)
{
    if (comma)
        s.replace(',', '.');
    bool ok = false;
    const double v = s.toDouble(&ok);
    return ok && std::isfinite(v) ? std::optional(v) : std::nullopt;
}

struct Laid {
    QChar sep;
    std::vector<QStringList> rows;
    int header = -1;
    bool named = false;     // TA's text layout: the names are "SigN" lines
    QStringList names;
};

// TA Instruments' text export names its columns one to a line: "Sig2
// Temperature (°C)", and the numbers follow "StartOfData".
QStringList signalNames(const QStringList &lines, int *start)
{
    QStringList names;
    static const QRegularExpression sig(R"(^Sig(\d+)\t(.*)$)");
    for (int i = 0; i < lines.size(); ++i) {
        if (const auto m = sig.match(lines[i]); m.hasMatch() && m.captured(1).toInt() == names.size() + 1)
            names << m.captured(2).trimmed();
        else if (lines[i].startsWith("StartOfData")) {
            *start = i;
            return names;
        }
    }
    return {};
}

std::optional<Laid> lay(const QStringList &lines)
{
    int start = 0;
    if (const QStringList names = signalNames(lines, &start); !blocks(names).empty()) {
        Laid l{'\t', {}, start, true, names};
        for (const QString &line : lines)
            l.rows.push_back(cells(line, '\t'));
        return l;
    }
    for (const QChar sep : {QChar(';'), QChar('\t'), QChar(','), QChar()}) {
        Laid l;
        l.sep = sep;
        for (const QString &line : lines) {
            l.rows.push_back(cells(line, sep));
            if (l.header < 0 && !blocks(l.rows.back()).empty()) {
                l.header = int(l.rows.size()) - 1;
                l.names = l.rows.back();
            }
        }
        if (l.header >= 0)
            return l;
    }
    return std::nullopt;
}

QStringList linesOf(const QByteArray &bytes)
{
    QStringList lines = decoded(bytes).split('\n');
    for (QString &l : lines)
        if (l.endsWith('\r'))
            l.chop(1);
    return lines;
}

QString sig(double v, int digits) { return QString::number(v, 'g', digits); }
QString modulusText(double pa) { return QString::number(pa * 1e-6, 'f', pa >= 1e8 ? 0 : pa >= 1e7 ? 1 : 2); }

QString filesText(const Dmta &d)
{
    if (d.files.empty())
        return {};
    const QString one = QFileInfo(d.files[0].path).fileName() + " (SHA-256 " + QString::fromLatin1(d.files[0].sha256.left(12)) + ")";
    return d.files.size() == 1 ? one : QString("%1 and %2 more").arg(one).arg(d.files.size() - 1);
}

} // namespace

bool looksLikeDmta(const QByteArray &bytes) { return lay(linesOf(bytes)).has_value(); }

DmtaOrError parseDmta(const QByteArray &bytes, const DmtaUnits &units)
{
    DmtaOrError r;
    const auto l = lay(linesOf(bytes));
    if (!l) {
        r.error = "no columns of temperature, storage modulus and loss modulus (or tan delta) were found";
        return r;
    }
    Dmta d;
    std::vector<Block> now = blocks(l->names);
    std::vector<int> target;             // each block's sample in d
    int dropped = 0;
    bool readNumbers = false;
    const auto begin = [&](int row) {
        target.clear();
        for (std::size_t k = 0; k < now.size(); ++k) {
            Block &b = now[k];
            // The sample's name: above the block, in the rows just over it.
            if (row > 0 && !l->named && now.size() > 1) {
                const int from = std::min({b.temperature, b.storage, b.tan >= 0 ? b.tan : b.storage});
                const int to = k + 1 < now.size() ? now[k + 1].temperature : int(l->rows[row].size());
                for (int i = from; i < to && i < l->rows[row - 1].size(); ++i) {
                    const QString &t = l->rows[row - 1][i];
                    if (!t.isEmpty() && t.compare("sample", Qt::CaseInsensitive) != 0 && column(t).role == Role::Other) {
                        b.name = t;
                        break;
                    }
                }
                // The names themselves carry the sample, the units follow.
            }
            int at = -1;
            for (std::size_t i = 0; i < d.samples.size(); ++i)
                if (now.size() > 1 ? i == k : d.samples[i].shear == b.shear)
                    at = int(i);
            if (at < 0) {
                at = int(d.samples.size());
                d.samples.push_back({b.name, b.shear, {}});
            }
            target.push_back(at);
        }
        readNumbers = false;
    };
    begin(l->header);
    // One mark for the whole file: a comma, where no cell has a point.
    bool comma = false;
    if (l->sep != ',') {
        int points = 0, commas = 0;
        for (std::size_t i = l->header + 1; i < l->rows.size(); ++i)
            for (const Block &b : now)
                if (b.storage < l->rows[i].size()) {
                    points += l->rows[i][b.storage].contains('.') || l->rows[i][b.temperature].contains('.');
                    commas += l->rows[i][b.storage].contains(',') || l->rows[i][b.temperature].contains(',');
                }
        comma = commas > 0 && points == 0;
    }

    for (std::size_t i = l->header + 1; i < l->rows.size(); ++i) {
        const QStringList &row = l->rows[i];
        if (!l->named)
            if (auto again = blocks(row); !again.empty()) {
                now = std::move(again);
                begin(int(i));
                continue;
            }
        for (std::size_t k = 0; k < now.size(); ++k) {
            Block &b = now[k];
            const auto cell = [&](int c) { return c >= 0 && c < row.size() ? row[c] : QString(); };
            const auto t = numeric(cell(b.temperature), comma), e = numeric(cell(b.storage), comma);
            if (!t || !e) {
                // The row under the names holds the units.
                if (!readNumbers) {
                    const auto take = [&](QString &unit, int c) {
                        QString u = cell(c);
                        u.remove(QRegularExpression(R"([\(\)\[\]])"));
                        if (unit.isEmpty() && !numeric(u, comma))
                            unit = u.trimmed();
                    };
                    take(b.temperatureUnit, b.temperature);
                    take(b.storageUnit, b.storage);
                    take(b.lossUnit, b.loss);
                    take(b.frequencyUnit, b.frequency);
                }
                continue;
            }
            readNumbers = true;
            QChar tu = temperatureUnit(b.temperatureUnit);
            if (tu.isNull())
                tu = temperatureUnit(units.temperature);
            double pu = pressure(b.storageUnit);
            if (pu == 0)
                pu = pressure(units.modulus);
            if (tu.isNull() && !r.unitsNeeded.contains("temperature"))
                r.unitsNeeded << "temperature";
            if (pu == 0 && !r.unitsNeeded.contains("modulus"))
                r.unitsNeeded << "modulus";
            DmtaPoint p;
            p.temperature = toCelsius(*t, tu);  // units still missing are asked for at the end
            p.storage = *e * pu;
            if (const auto loss = numeric(cell(b.loss), comma)) {
                const double lu = pressure(b.lossUnit);
                p.loss = *loss * (lu > 0 ? lu : pu);
            } else if (const auto tan = numeric(cell(b.tan), comma)) {
                p.loss = *tan * p.storage;
            } else {
                ++dropped;
                continue;
            }
            if (const auto f = numeric(cell(b.frequency), comma); f && *f > 0) {
                double fu = frequencyFactor(b.frequencyUnit);
                if (fu == 0)
                    fu = frequencyFactor(units.frequency);
                if (fu == 0 && !r.unitsNeeded.contains("frequency"))
                    r.unitsNeeded << "frequency";
                p.frequency = *f * fu;
            }
            if ((pu > 0 && p.storage <= 0) || p.temperature < -273.15) {
                ++dropped;
                continue;
            }
            d.samples[target[k]].points.push_back(p);
        }
    }
    if (!r.unitsNeeded.isEmpty()) {
        r.error = "the file does not say the unit of the " + r.unitsNeeded.join(" and the ");
        return r;
    }
    std::erase_if(d.samples, [](const DmtaSample &s) { return s.points.empty(); });
    if (d.samples.empty()) {
        r.error = "the columns of a DMTA test are there, but no numbers under them";
        return r;
    }
    if (dropped > 0)
        d.notes << QString("%1 row(s) left out: no loss modulus, or a storage modulus of zero or less").arg(dropped);
    for (const DmtaSample &s : d.samples)
        if (!s.points[0].frequency) {
            d.notes << "the file does not say the frequency";
            break;
        }
    r.dmta = d;
    return r;
}

DmtaOrError readDmta(const QStringList &paths, const DmtaUnits &units)
{
    DmtaOrError all;
    Dmta d;
    std::vector<std::vector<std::vector<DmtaPoint>>> parts;  // by sample, by file
    for (const QString &path : paths) {
        const QString name = QFileInfo(path).fileName();
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            all.error = name + ": " + f.errorString();
            return all;
        }
        const QByteArray bytes = f.readAll();
        if (bytes.startsWith("PK\x03\x04") || bytes.startsWith("\xD0\xCF\x11\xE0")) {
            all.error = name + " is an Excel workbook: save its sheet as CSV and open that";
            return all;
        }
        DmtaOrError one = parseDmta(bytes, units);
        if (!one.dmta) {
            one.error = name + ": " + one.error;
            return one;
        }
        d.files.push_back({path, QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()});
        for (const QString &n : one.dmta->notes) {
            const QString said = paths.size() > 1 ? name + ": " + n : n;
            d.notes << said;
        }
        if (d.samples.empty()) {
            d.samples = one.dmta->samples;
            for (const DmtaSample &s : d.samples)
                parts.push_back({s.points});
            continue;
        }
        if (one.dmta->samples.size() != d.samples.size()) {
            all.error = name + " does not hold the same samples as " + QFileInfo(paths[0]).fileName();
            return all;
        }
        for (std::size_t i = 0; i < d.samples.size(); ++i) {
            if (d.samples[i].shear != one.dmta->samples[i].shear || d.samples[i].name != one.dmta->samples[i].name) {
                all.error = name + " does not hold the same samples as " + QFileInfo(paths[0]).fileName();
                return all;
            }
            parts[i].push_back(one.dmta->samples[i].points);
        }
    }
    // Files come in the order they were picked, which says nothing: the
    // coldest first.
    if (paths.size() > 1)
        for (std::size_t i = 0; i < d.samples.size(); ++i) {
            std::stable_sort(parts[i].begin(), parts[i].end(), [](const auto &a, const auto &b) {
                const auto mean = [](const std::vector<DmtaPoint> &p) {
                    double m = 0;
                    for (const DmtaPoint &q : p)
                        m += q.temperature / double(p.size());
                    return m;
                };
                return mean(a) < mean(b);
            });
            d.samples[i].points.clear();
            for (const auto &p : parts[i])
                d.samples[i].points.insert(d.samples[i].points.end(), p.begin(), p.end());
        }
    if (d.samples.empty())
        all.error = "no file was given";
    else
        all.dmta = d;
    return all;
}

std::vector<double> dmtaFrequencies(const DmtaSample &s)
{
    std::vector<double> f;
    for (const DmtaPoint &p : s.points)
        if (p.frequency)
            f.push_back(*p.frequency);
    std::sort(f.begin(), f.end());
    std::vector<double> out;
    for (double v : f)
        if (out.empty() || v > out.back() * 1.01)
            out.push_back(v);
    return out;
}

std::optional<double> dmtaUsualFrequency(const DmtaSample &s)
{
    const auto f = dmtaFrequencies(s);
    if (f.empty())
        return std::nullopt;
    return *std::min_element(f.begin(), f.end(), [](double a, double b) {
        return std::abs(std::log(a)) < std::abs(std::log(b));
    });
}

QString dmtaFrequencyText(const std::optional<double> &hz)
{
    return hz ? sig(*hz, 3) + " Hz" : QStringLiteral("frequency not given");
}

DmtaResult analyseDmta(const DmtaSample &s, std::optional<double> frequency,
                       const ms::analysis::TemperatureRange &between)
{
    DmtaResult r;
    r.frequency = frequency;
    std::vector<ms::analysis::DynamicPoint> p;
    for (const DmtaPoint &q : s.points)
        if (!frequency || (q.frequency && *q.frequency >= *frequency * 0.9999 && *q.frequency <= *frequency * 1.01))
            p.push_back({q.temperature, q.storage, q.loss});
    r.curve = ms::analysis::dynamicCurve(p);
    r.between = between;
    r.transition = ms::analysis::glassTransition(r.curve, between);
    if (between)
        r.notes << QString("the glass transition was looked for between %1 and %2 °C, as chosen")
                       .arg(sig(between->first, 4), sig(between->second, 4));
    if (r.curve.molten > 0)
        r.notes << QString("%1 point(s) at the hot end left out: the sample no longer carries anything there").arg(r.curve.molten);
    if (r.curve.turned)
        r.notes << QString("the run heats and cools; only its longest stretch, %1 to %2 °C, is used")
                       .arg(sig(r.curve.points.front().temperature, 3), sig(r.curve.points.back().temperature, 3));
    if (r.curve.points.size() >= 8 && r.curve.spacing > 2)
        r.notes << QString("the temperatures are %1 °C apart; the glass transition is no finer than that")
                       .arg(sig(r.curve.spacing, 2));
    return r;
}

std::vector<DmtaLine> dmtaLines(const DmtaSample &s, const DmtaResult &r, double at)
{
    const QString m = s.shear ? "G" : "E";
    const QString hz = dmtaFrequencyText(r.frequency);
    std::vector<DmtaLine> out;
    const auto v = ms::analysis::dynamicAt(r.curve, at);
    const QString there = QString("%1 °C, %2").arg(sig(at, 4), hz);
    const QString none = QString("%1 °C was not measured").arg(sig(at, 4));
    out.push_back({m + "'", s.shear ? "Shear storage modulus" : "Storage modulus", v ? modulusText(v->storage) : "", "MPa", v ? there : none});
    out.push_back({m + "''", s.shear ? "Shear loss modulus" : "Loss modulus", v ? modulusText(v->loss) : "", "MPa", v ? there : none});
    out.push_back({"tan delta", "Damping", v ? sig(v->tanDelta(), 3) : "", "", v ? there : none});
    const auto &g = r.transition;
    const auto tg = [&](const char *id, const QString &name, const Reading &x, const QString &how) {
        out.push_back({id, name, x.temperature ? QString::number(*x.temperature, 'f', 1) : "", "°C",
                       x.temperature ? how + ", " + hz : QString::fromStdString(x.why)});
    };
    tg("Tg", "Glass transition", g.inflection, "inflection of " + m + "'");
    tg("Tonset", "Onset of the transition", g.onset, "where the tangents to " + m + "' meet");
    tg("Tloss", "Peak of the loss modulus", g.lossPeak, "highest " + m + "''");
    tg("Ttan", "Peak of tan delta", g.tanDeltaPeak, "highest tan delta, " + sig(g.tanDeltaHeight, 3));
    return out;
}

TakenFromTest takeFromDmta(const Dmta &d, const DmtaSample &s, const DmtaResult &r, double at,
                           std::optional<double> poisson)
{
    TakenFromTest t;
    const QString by = "by DMTA at " + dmtaFrequencyText(r.frequency) + ", from " + filesText(d)
                       + (d.samples.size() > 1 && !s.name.isEmpty() ? ", " + s.name : QString());
    const QString there = sig(at, 4) + " °C";
    const double toE = s.shear ? (poisson ? 2 * (1 + *poisson) : 0) : 1;
    if (const auto v = ms::analysis::dynamicAt(r.curve, at)) {
        const CardSource from{"measured", QString(s.shear ? "G' " : "E' ") + by + ", at " + there};
        const QString mpa = QString::number(v->storage * 1e-6, 'g', 4);
        if (s.shear)
            t.values["ShearModulus"] = {mpa, "MPa", from, true};
        if (toE > 0)
            t.values["YoungsModulus"] = {QString::number(v->storage * toE * 1e-6, 'g', 4), "MPa",
                                         s.shear ? CardSource{"measured", "2 (1 + v) G' " + by + ", at " + there} : from, true};
        // Vibrating at resonance, the damping ratio is half of tan delta.
        if (const double z = v->tanDelta() / 2; z > 0 && z < 1)
            t.values["Damping"] = {sig(z, 3), {}, {"measured", "half of tan delta " + by + ", at " + there}, true};
    }
    if (const auto &g = r.transition.inflection; g.temperature)
        t.values["GlassTransition"] = {QString::number(*g.temperature, 'f', 1), "°C",
                                       {"measured", "inflection of the storage modulus " + by}, true};
    if (toE > 0 && r.curve.points.size() > 1) {
        const double from = r.curve.points.front().temperature, to = r.curve.points.back().temperature;
        const auto put = [&](double c) {
            if (const auto v = ms::analysis::dynamicAt(r.curve, c))
                t.elastic.push_back({c + 273.15, QString::number(v->storage * toE, 'g', 4).toDouble(), std::nullopt});
        };
        // A solver draws straight lines between the values: where the
        // stiffness changes by more than a tenth, every 2 C.
        for (double c = std::ceil(from / 10) * 10; c <= to; c += 10) {
            put(c);
            const auto here = ms::analysis::dynamicAt(r.curve, c), next = ms::analysis::dynamicAt(r.curve, c + 10);
            if (here && next && std::abs(std::log(next->storage / here->storage)) > 0.1)
                for (int k = 2; k < 10; k += 2)
                    put(c + k);
        }
        if (t.elastic.size() < 2)
            t.elastic.clear();
        else
            t.elasticSource = {"measured", QString(s.shear ? "2 (1 + v) G' " : "E' ") + by};
    }
    if (!s.name.isEmpty())
        t.values["Name"] = {s.name, {}, {}, true};
    return t;
}

QString dmtaCsv(const Dmta &d, const DmtaSample &s, const DmtaResult &r, double at, const CsvFormat &format)
{
    const auto row = [&](QStringList cells) {
        if (format.decimal != '.')
            for (QString &c : cells)
                c.replace('.', format.decimal);
        return cells.join(format.separator) + "\n";
    };
    QString o = QString("# %1 %2, DMTA\n").arg(applicationName(), applicationVersion());
    for (const DmtaFile &f : d.files)
        o += "# file: " + QFileInfo(f.path).fileName() + ", SHA-256 " + f.sha256 + "\n";
    if (!s.name.isEmpty())
        o += "# sample: " + s.name + "\n";
    o += "# frequency: " + dmtaFrequencyText(r.frequency) + "\n";
    for (const DmtaLine &l : dmtaLines(s, r, at))
        o += QString("# %1 (%2): %3; %4\n").arg(l.name, l.id, l.value.isEmpty() ? QString("not determined") : (l.value + " " + l.unit).trimmed(), l.how);
    for (const QString &n : d.notes + r.notes)
        o += "# note: " + n + "\n";
    const QString m = s.shear ? "shear_" : "";
    o += row({"temperature_C", m + "storage_modulus_Pa", m + "loss_modulus_Pa", "tan_delta"});
    for (const auto &p : r.curve.points)
        o += row({sig(p.temperature, 10), sig(p.storage, 10), sig(p.loss, 10), sig(p.loss / p.storage, 10)});
    return o;
}

QString dmtaReportHtml(const Dmta &d, const DmtaSample &s, const DmtaResult &r, double at, const QString &chartSrc)
{
    const auto esc = [](const QString &x) { return x.toHtmlEscaped(); };
    QString h = "<!DOCTYPE html>\n<html><head><meta charset=\"utf-8\"><title>DMTA report</title></head><body>\n";
    h += "<h1>Dynamic mechanical analysis</h1>\n";
    if (!s.name.isEmpty())
        h += "<h2>" + esc(s.name) + "</h2>\n";
    h += "<p>" + esc(dmtaFrequencyText(r.frequency)) + (s.shear ? ", shear" : "") + "</p>\n";
    if (!chartSrc.isEmpty())
        h += "<p><img src=\"" + chartSrc + "\" width=\"640\"></p>\n";
    h += "<table border=\"1\" cellspacing=\"0\" cellpadding=\"4\"><tr><th align=\"left\">Result</th><th align=\"left\">Value</th><th align=\"left\">How, or why not</th></tr>\n";
    for (const DmtaLine &l : dmtaLines(s, r, at))
        h += "<tr><td>" + esc(l.name) + " (" + esc(l.id) + ")</td><td>"
             + (l.value.isEmpty() ? QString("not determined") : esc((l.value + " " + l.unit).trimmed())) + "</td><td>" + esc(l.how) + "</td></tr>\n";
    h += "</table>\n<p>The glass transition is read as ISO 6721-11:2012 defines it. It moves with the frequency and "
         "the heating rate; a value at one heating rate is not the standard's value, which is extrapolated to none.</p>\n";
    for (const QString &n : d.notes + r.notes)
        h += "<p>Note: " + esc(n) + "</p>\n";
    h += "<h3>From</h3>\n";
    for (const DmtaFile &f : d.files)
        h += "<p>" + esc(QFileInfo(f.path).fileName()) + "<br>SHA-256 " + esc(QString::fromLatin1(f.sha256)) + "</p>\n";
    h += "<p>" + esc(applicationName()) + " " + esc(applicationVersion()) + ", build " + esc(applicationBuild()) + "</p>\n</body></html>\n";
    return h;
}

} // namespace ms::core
