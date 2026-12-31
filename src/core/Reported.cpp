#include "core/Reported.h"

#include "core/Results.h"
#include "core/Session.h"

#include <QJsonArray>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>

namespace ms::core {

namespace {

using ms::analysis::AnalysisResult;
using ms::analysis::CurveMethod;
using ms::analysis::TensionMethod;

// SI per unit, for the SI units results have.
std::optional<double> toSi(const QString &unit, const QString &si)
{
    static const std::map<QString, std::map<QString, double>> t{
        {"Pa", {{"Pa", 1}, {"kPa", 1e3}, {"MPa", 1e6}, {"N/mm2", 1e6}, {"N/mm²", 1e6}, {"GPa", 1e9}}},
        {"N", {{"N", 1}, {"kN", 1e3}, {"MN", 1e6}}},
        {"1", {{"1", 1}, {"%", 1e-2}, {"mm/mm", 1}}},
    };
    const auto a = t.find(si);
    if (a == t.end())
        return std::nullopt;
    const auto b = a->second.find(unit);
    return b == a->second.end() ? std::nullopt : std::optional<double>(b->second);
}

const QRegularExpression &numberRe()
{
    static const QRegularExpression re(R"(^\s*([+-]?\d+(?:[.,](\d+))?(?:[eE]([+-]?\d+))?)\s*(.*?)\s*$)");
    return re;
}

struct Number {
    double value = 0;
    double half = 0;  // half of its last digit
};

std::optional<Number> number(const QString &text)
{
    const auto m = numberRe().match(text);
    if (!m.hasMatch() || !m.captured(4).isEmpty())
        return std::nullopt;
    bool ok = false;
    const double v = m.captured(1).replace(',', '.').toDouble(&ok);
    if (!ok || !std::isfinite(v))
        return std::nullopt;
    return Number{v, 0.5 * std::pow(10.0, m.captured(3).toInt() - int(m.captured(2).size()))};
}

QString percent(double fraction) { return QString::number(std::fabs(fraction) * 100.0, 'g', 2) + " %"; }

QString shown(double si, const ProfileResult &r) { return reportedText(si, r) + " " + r.reportUnit; }

struct Item {
    const ProfileResult *result = nullptr;
    double ours = 0, theirs = 0, tol = 0;  // SI
    bool differs = false;
    int row = 0;
};

// The engine again on the same curve, with another method.
AnalysisResult again(const Analysis &a, const std::function<void(TensionMethod &)> &tension,
                     const std::function<void(CurveMethod &)> &curve)
{
    if (a.profile.mode == "tension") {
        TensionMethod m = a.profile.method;
        tension(m);
        return ms::analysis::analyseTension(a.imported.input, m);
    }
    CurveMethod m = a.profile.curve;
    curve(m);
    ms::analysis::CurveInput in;
    in.stress = a.stress;
    in.strain = a.strain;
    // The force in the direction of the test, as the stress is.
    in.force = a.imported.input.force;
    double most = 0, sign = 1;
    for (std::size_t i = 0; i < in.force.size(); ++i)
        if (std::isfinite(in.force[i]) && std::fabs(in.force[i]) > most) {
            most = std::fabs(in.force[i]);
            sign = (in.force[i] < 0) == (in.stress[i] < 0) ? 1 : -1;
        }
    for (double &f : in.force)
        f *= sign;
    return ms::analysis::analyseCurve(in, m);
}

std::optional<double> valueOf(const AnalysisResult &r, const QString &key)
{
    const auto it = r.results.find(key.toStdString());
    if (it == r.results.end() || !it->second.determined || !std::isfinite(it->second.value))
        return std::nullopt;
    return it->second.value;
}

struct Trial {
    QString code, what;
    AnalysisResult result;
    bool elastic = true;  // a window that ends before the metal yields
};

// What a class 0.5 testing machine (ISO 7500-1) or extensometer (ISO 9513)
// may be off by.
constexpr double kSmall = 0.005;

std::vector<Trial> trials(const Analysis &a)
{
    std::vector<Trial> out;
    const auto noC = [](CurveMethod &) {};
    const bool tension = a.profile.mode == "tension";

    // The other zero point.
    const bool fromLine = tension ? a.profile.method.strainFromElasticLine
                                  : a.profile.curve.zero == CurveMethod::Zero::ElasticLine;
    out.push_back({"zero-point",
                   fromLine ? "counting strain from the recorded zero, not from where the elastic line meets zero stress"
                            : "counting strain from where the elastic line meets zero stress, not from the recorded zero",
                   again(a, [&](TensionMethod &m) { m.strainFromElasticLine = !fromLine; },
                         [&](CurveMethod &m) {
                             m.zero = fromLine ? CurveMethod::Zero::AsRecorded : CurveMethod::Zero::ElasticLine;
                         })});

    // Other parts of the curve for the stiffness line.
    const auto pct = [](double v) { return QString::number(v * 100.0, 'g', 4); };
    static const std::pair<double, double> strains[] = {
        {0.0005, 0.0025}, {0.001, 0.003}, {0.0005, 0.0015}, {0.001, 0.0025}, {0.0002, 0.001},
        {0.0002, 0.002},  {0.0, 0.0005},  {0.0, 0.001},     {0.0, 0.0025},   {0.002, 0.005}};
    // Where a metal yields, in elastic strain: a line that goes past it may
    // be how a wrong value came about, but is no usual choice.
    double yield = INFINITY;
    if (tension && a.profile.method.modulusAxis == TensionMethod::Axis::Stress)
        if (const auto e = valueOf(a.result, "E"); e && *e > 0)
            for (const char *id : {"ReH", "Rp0.2"})
                if (const auto v = valueOf(a.result, id))
                    yield = std::min(yield, *v / *e);
    // An extensometer's recorded zero is wherever it was switched on (BAM's
    // starts at -0.07 %), so the windows are counted from the curve's own.
    // The curve modes do that themselves.
    double x0 = 0;
    if (tension)
        if (const auto e = a.result.results.find("E"); e != a.result.results.end() && e->second.fit)
            x0 = -e->second.fit->intercept / e->second.fit->slope;
    for (const auto &[from, to] : strains)
        out.push_back({"modulus-window",
                       "a stiffness line fitted from " + pct(from) + " to " + pct(to) + " % strain",
                       again(a, [f = from + x0, t = to + x0](TensionMethod &m) {
                                 m.modulusAxis = TensionMethod::Axis::Strain;
                                 m.modulusFrom = f;
                                 m.modulusTo = t;
                             },
                             [f = from, t = to](CurveMethod &m) {
                                 m.modulus = CurveMethod::Modulus::StrainWindow;
                                 m.windowOnRecordedStrain = false;
                                 m.modulusFrom = f;
                                 m.modulusTo = t;
                             }),
                       to < yield});
    if (tension) {
        static const std::pair<double, double> stresses[] = {
            {0.1, 0.3}, {0.1, 0.4}, {0.1, 0.5}, {0.2, 0.4}, {0.2, 0.5}, {0.2, 0.6}, {0.05, 0.3}, {0.3, 0.6}};
        for (const auto &[from, to] : stresses)
            out.push_back({"modulus-window",
                           "a stiffness line fitted from " + pct(from) + " to " + pct(to) + " % of the yield or proof strength",
                           again(a, [f = from, t = to](TensionMethod &m) {
                                     m.modulusAxis = TensionMethod::Axis::Stress;
                                     m.modulusFrom = f;
                                     m.modulusTo = t;
                                 }, noC)});
    }
    return out;
}

QJsonObject cause(const QString &code, const QString &detail)
{
    return QJsonObject{{"code", code}, {"detail", detail}};
}

// Theirs is ours in another unit, or a power of ten away.
std::optional<QJsonObject> unitSlip(const Item &i)
{
    struct Slip { double theirsOverOurs; QString text; };
    std::vector<Slip> slips{{1e3, "It is 1000 times MatterSense's"}, {1e-3, "It is a thousandth of MatterSense's"},
                            {1e6, "It is a million times MatterSense's"}, {1e-6, "It is a millionth of MatterSense's"}};
    if (i.result->unit == "1") {
        slips.push_back({1e2, "It is 100 times MatterSense's: percent and fraction mixed up"});
        slips.push_back({1e-2, "It is a hundredth of MatterSense's: percent and fraction mixed up"});
    } else if (i.result->unit == "Pa") {
        slips.push_back({1 / 6.894757293, "It is MatterSense's in ksi (or Msi), given as " + i.result->reportUnit});
        slips.push_back({1 / 9.80665, "It is MatterSense's in kgf/mm2, given as " + i.result->reportUnit});
    } else if (i.result->unit == "N") {
        slips.push_back({1 / 9.80665, "It is MatterSense's in kgf, given as newtons"});
        slips.push_back({1 / 4.4482216153, "It is MatterSense's in lbf, given as newtons"});
    }
    for (const Slip &s : slips) {
        const double want = i.ours * s.theirsOverOurs;
        if (std::fabs(i.theirs - want) <= std::max(0.005 * std::fabs(want), 1e-12))
            return cause("unit", s.text + (s.text.contains(':') || s.text.contains("given as")
                                               ? QString(".") : QString(": a unit written wrongly.")));
    }
    return std::nullopt;
}

// Several values off by the same factor: the one scale they share.
struct Scale { double factor = 1; int count = 0; };
std::optional<Scale> sharedScale(const std::vector<Item> &items, const std::function<bool(const Item &)> &of)
{
    double lo = -INFINITY, hi = INFINITY;
    int n = 0, differ = 0;
    for (const Item &i : items) {
        if (!of(i) || !(std::fabs(i.ours) > 0))
            continue;
        const double r = i.theirs / i.ours, u = i.tol / std::fabs(i.ours);
        lo = std::max(lo, r - u);
        hi = std::min(hi, r + u);
        ++n;
        differ += i.differs;
    }
    if (n < 2 || differ < 2 || lo > hi || (lo <= 1 && hi >= 1))
        return std::nullopt;
    return Scale{(lo + hi) / 2, n};
}

// How much |x| there is per |y| where |y| is largest.
double ratioAtMost(const std::vector<double> &x, const std::vector<double> &y)
{
    double most = 0, r = NAN;
    for (std::size_t i = 0; i < x.size() && i < y.size(); ++i)
        if (std::isfinite(x[i]) && std::isfinite(y[i]) && std::fabs(y[i]) > most) {
            most = std::fabs(y[i]);
            r = std::fabs(x[i] / y[i]);
        }
    return r;
}

bool isModulus(const ProfileResult &r) { return r.quantity == "E" || r.quantity == "modulus"; }

} // namespace

std::optional<ReportedValue> parseReported(const QString &result, const QString &text)
{
    const auto m = numberRe().match(text);
    if (!m.hasMatch() || m.captured(4).contains(QRegularExpression(R"([\s\d]*\d$|^\d|\s)"))) {
        // "N/mm2" ends in a digit and is a unit all the same.
        if (!m.hasMatch() || m.captured(4) != "N/mm2")
            return std::nullopt;
    }
    return ReportedValue{result, m.captured(1), m.captured(4)};
}

QJsonObject compareReported(const Analysis &a, const ReportedValues &reported)
{
    QJsonArray rows;
    std::vector<Item> items;
    for (const ReportedValue &v : reported.values) {
        const ProfileResult *pr = nullptr;
        for (const ProfileResult &r : a.profile.results)
            if (r.id == v.result)
                pr = &r;
        QJsonObject o{{"result", v.result}, {"value", v.value},
                      {"unit", v.unit.isEmpty() && pr ? pr->reportUnit : v.unit}};
        auto unreadable = [&](const QString &why) {
            o["status"] = "unreadable";
            o["detail"] = why;
            rows.append(o);
        };
        if (!pr) {
            unreadable("the procedure has no result called \"" + v.result + "\"");
            continue;
        }
        const auto n = number(v.value);
        if (!n) {
            unreadable("\"" + v.value + "\" is not a number");
            continue;
        }
        const auto si = toSi(o.value("unit").toString(), pr->unit);
        if (!si) {
            unreadable("\"" + v.unit + "\" is not a unit MatterSense reads for " + v.result);
            continue;
        }
        const double theirs = n->value * *si;
        o["si"] = theirs;
        const auto ours = valueOf(a.result, pr->key);
        if (!ours) {
            const auto it = a.result.results.find(pr->key.toStdString());
            o["status"] = "not-determined";
            o["detail"] = "MatterSense has no value to compare: "
                          + (it == a.result.results.end() ? QString("not found")
                                                          : QString::fromStdString(it->second.reason));
            rows.append(o);
            continue;
        }
        // Each number stands for everything that rounds to it; the same when
        // the two could be one value.
        const double step = pr->rounding * toSi(pr->reportUnit, pr->unit).value_or(0);
        Item i{pr, *ours, theirs, std::max(n->half * *si, step / 2) * (1 + 1e-9), false, int(rows.size())};
        i.differs = std::fabs(theirs - *ours) > i.tol;
        o["status"] = i.differs ? "differs" : "same";
        o["difference"] = theirs - *ours;
        if (*ours != 0)
            o["difference_rel"] = (theirs - *ours) / std::fabs(*ours);
        rows.append(o);
        items.push_back(i);
    }

    // --- What would explain a difference -------------------------------------
    std::vector<Trial> tried;
    if (std::any_of(items.begin(), items.end(), [](const Item &i) { return i.differs; }))
        tried = trials(a);

    const auto strength = [](const Item &i) { return i.result->unit == "Pa" && !isModulus(*i.result); };
    const auto strain = [](const Item &i) { return i.result->unit == "1"; };
    const auto force = [](const Item &i) { return i.result->unit == "N"; };
    const auto stresses = sharedScale(items, strength), strains = sharedScale(items, strain);
    const auto small = [](const Item &i) { return std::fabs(i.theirs - i.ours) < kSmall * std::fabs(i.ours); };
    const bool forceSame = std::any_of(items.begin(), items.end(),
                                       [&](const Item &i) { return force(i) && (!i.differs || small(i)); });

    for (const Item &i : items) {
        if (!i.differs)
            continue;
        QJsonArray causes;
        const auto fits = [&](double v) { return std::fabs(v - i.theirs) <= i.tol; };
        if (const auto u = unitSlip(i))
            causes.append(*u);
        // It is another of the results.
        for (const ProfileResult &r : a.profile.results) {
            if (r.id == i.result->id || r.unit != i.result->unit || isModulus(r) != isModulus(*i.result))
                continue;
            if (const auto v = valueOf(a.result, r.key); v && fits(*v))
                causes.append(cause("other-result", "It is MatterSense's " + r.id + ", " + shown(*v, r) + " ("
                                                        + r.name + ")."));
        }
        if (stresses && strength(i)) {
            const QString by = percent(stresses->factor - 1) + (stresses->factor > 1 ? " higher" : " lower");
            QString text = QString("All %1 strengths are %2 than MatterSense's, ").arg(stresses->count).arg(by);
            if (a.profile.mode == "flexure") {
                text += "as another width, thickness or span would make them.";
            } else {
                const double area = ratioAtMost(a.imported.input.force, a.stress);
                text += "as a cross-section of " + QString::number(area / stresses->factor * 1e6, 'g', 4)
                        + " mm2 instead of " + QString::number(area * 1e6, 'g', 4) + " mm2 would make them";
                text += forceSame ? "; the maximum force is the same." : ".";
            }
            causes.append(cause("cross-section", text));
        }
        if (strains && strain(i)) {
            const QString by = percent(strains->factor - 1) + (strains->factor > 1 ? " higher" : " lower");
            QString text = QString("All %1 strains are %2 than MatterSense's").arg(strains->count).arg(by);
            const double length = ratioAtMost(a.imported.input.extension, a.strain);
            if (a.profile.mode == "flexure")
                text += ", as another thickness or span would make them.";
            else if (a.imported.extensionIsStrain)
                text += ".";
            else
                text += ", as a gauge length of " + QString::number(length / strains->factor * 1e3, 'g', 4)
                        + " mm instead of " + QString::number(length * 1e3, 'g', 4) + " mm would make them.";
            causes.append(cause("gauge-length", text));
        }
        // Another way of finding it. Of the windows that give the value, the
        // one that comes nearest.
        const Trial *best = nullptr;
        double bestAway = 0, lo = INFINITY, hi = -INFINITY;
        for (const Trial &t : tried) {
            const auto v = valueOf(t.result, i.result->key);
            if (!v)
                continue;
            if (t.code == "modulus-window" && t.elastic) {
                lo = std::min(lo, *v);
                hi = std::max(hi, *v);
            }
            // A trial that does not move our value explains nothing.
            if (!fits(*v))
                continue;
            if (t.code == "zero-point") {
                causes.append(cause(t.code, "It comes from " + t.what + ": " + shown(*v, *i.result) + "."));
            } else if (!best || std::fabs(*v - i.theirs) < bestAway) {
                best = &t;
                bestAway = std::fabs(*v - i.theirs);
            }
        }
        if (best)
            causes.append(cause(best->code, "It comes from " + best->what + ": "
                                                + shown(*valueOf(best->result, i.result->key), *i.result) + "."));
        QJsonObject o = rows[i.row].toObject();
        o["causes"] = causes;
        if (causes.isEmpty()) {
            QString text = small(i) ? QString("Less than 0.5 %, which a class 0.5 machine or extensometer may be off by")
                                    : QString("None of the usual causes gives this value");
            if (!small(i) && isModulus(*i.result) && lo <= hi)
                text += "; the usual parts of the curve give " + shown(lo, *i.result) + " to " + shown(hi, *i.result);
            o["detail"] = text + ".";
        }
        rows[i.row] = o;
    }
    return QJsonObject{{"from", reported.from}, {"values", rows}};
}

QJsonObject reportedFor(const QJsonObject &results, const QString &id)
{
    for (const QJsonValue &v : results.value("reported_values").toObject().value("values").toArray())
        if (v.toObject().value("result").toString() == id)
            return v.toObject();
    return {};
}

QString differenceText(const QJsonObject &c)
{
    const QString status = c.value("status").toString();
    if (status == "same")
        return "the same";
    if (status == "differs") {
        if (!c.contains("difference_rel"))
            return "differs";
        const double r = c.value("difference_rel").toDouble();
        return percent(r) + (r > 0 ? " higher" : " lower");
    }
    if (status == "not-determined")
        return "nothing to compare";
    return status == "unreadable" ? "not read" : QString();
}

ReportedValues reportedInFile(const Table &table, const QString &profile)
{
    ReportedValues out;
    if (table.results.empty() || profile.isEmpty())
        return out;
    const auto p = loadProfile(profile);
    if (!p.profile || p.profile->mode != "tension")
        return out;
    std::set<std::pair<QString, QString>> rows;
    for (const FileResult &r : table.results)
        rows.insert({r.table, r.row});
    if (rows.size() != 1)
        return out;
    static const std::map<QString, QString> names{
        {"Maximum Force", "Fm"},
        {"Tensile stress at Maximum Force", "Rm"},
        {"Tensile stress at Tensile strength", "Rm"},
        {"Modulus (Automatic Young's)", "E"},
        {"Tensile stress at Yield (Offset 0.2 %)", "Rp0.2"},
    };
    std::set<QString> have;
    for (const FileResult &r : table.results) {
        const auto it = names.find(r.name);
        if (it == names.end() || !number(r.value))
            continue;
        for (const ProfileResult &pr : p.profile->results)
            if (pr.quantity == it->second && have.insert(pr.id).second)
                out.values.push_back({pr.id, r.value, r.unit});
    }
    if (!out.values.empty())
        out.from = "the machine's software";
    return out;
}

} // namespace ms::core
