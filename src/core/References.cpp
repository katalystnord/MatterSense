#include "core/References.h"

#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <map>

namespace ms::core {

namespace {

const std::map<QString, double> &strainUnits()
{
    static const std::map<QString, double> u{{"%", 1e-2}, {"1", 1.0}};
    return u;
}

const std::map<QString, double> &stressUnits()
{
    static const std::map<QString, double> u{
        {"MPa", 1e6}, {"N/mm2", 1e6}, {"GPa", 1e9}, {"kPa", 1e3}, {"Pa", 1.0}};
    return u;
}

struct Graph {
    QString name;          // empty in a file of one graph
    QJsonArray series;
};

struct Parsed {
    std::vector<Graph> graphs;
    QByteArray sha256;
};

std::optional<Parsed> parse(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = "cannot read " + path;
        return std::nullopt;
    }
    const QByteArray bytes = f.readAll();
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &pe);
    Parsed p;
    p.sha256 = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
    const QJsonObject root = doc.object();
    if (root.value("series").isArray())
        p.graphs.push_back({{}, root.value("series").toArray()});
    QStringList others;
    for (const QJsonValue &v : root.value("graphs").toArray()) {
        const QJsonObject g = v.toObject();
        const QString name = g.value("graph").toString();
        const QJsonValue series = g.value("data").toObject().value("series");
        if (series.isArray())
            p.graphs.push_back({name, series.toArray()});
        else
            others << "\"" + name + "\" (" + g.value("graphType").toString() + ")";
    }
    if (p.graphs.empty()) {
        if (error)
            *error = !others.isEmpty()
                         ? path + " holds graphs without curves: " + others.join(", ")
                         : path + " is not a PlotTracer JSON export (no list of \"series\" or \"graphs\")";
        return std::nullopt;
    }
    return p;
}

QString unitIn(const QString &label)
{
    static const QRegularExpression br(R"([\(\[]\s*([^\)\]]+?)\s*[\)\]])");
    const auto m = br.match(label);
    if (!m.hasMatch())
        return {};
    const QString u = m.captured(1);
    if (u == "mm/mm" || u == "m/m" || u == "-")
        return "1";
    if (u == "N/mm²")
        return "N/mm2";
    return u;
}

} // namespace

QStringList referenceStrainUnits() { return {"%", "1"}; }
QStringList referenceStressUnits() { return {"MPa", "N/mm2", "GPa", "kPa", "Pa"}; }

std::optional<PlotTracerFile> readPlotTracer(const QString &path, QString *error)
{
    const auto p = parse(path, error);
    if (!p)
        return std::nullopt;
    PlotTracerFile out;
    out.path = path;
    out.sha256 = p->sha256;
    for (const Graph &g : p->graphs)
    for (const QJsonValue &v : g.series) {
        const QJsonObject o = v.toObject();
        PlotTracerSeries s;
        s.graph = g.name;
        s.name = o.value("name").toString();
        s.relation = o.value("relation").toObject().value("role").toString();
        const QJsonArray pts = o.value("points").toArray();
        s.points = int(pts.size());
        for (const QJsonValue &pv : pts)
            for (const QString &k : pv.toObject().keys())
                if (!s.columns.contains(k))
                    s.columns << k;
        out.series.push_back(s);
    }
    return out;
}

ReferenceColumns guessReferenceColumns(const PlotTracerSeries &s)
{
    static const QRegularExpression strainRe(
        R"(strain|extension|elongation|deformation|deflection|dehnung|ε|%)",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression stressRe(R"(stress|spannung|σ|Pa\b|N/mm)",
                                             QRegularExpression::CaseInsensitiveOption);
    ReferenceColumns g;
    for (const QString &c : s.columns) {
        if (g.strainColumn.isEmpty() && strainRe.match(c).hasMatch() && !stressRe.match(c).hasMatch())
            g.strainColumn = c;
        else if (g.stressColumn.isEmpty() && stressRe.match(c).hasMatch())
            g.stressColumn = c;
    }
    // PlotTracer names a figure's axes X and Y and nothing more: strain is
    // drawn along X. The units are the user's to say.
    if (g.strainColumn.isEmpty() && g.stressColumn.isEmpty() && s.columns.contains("X")
        && s.columns.contains("Y")) {
        g.strainColumn = "X";
        g.stressColumn = "Y";
    }
    const QString su = unitIn(g.strainColumn), tu = unitIn(g.stressColumn);
    g.strainUnit = strainUnits().count(su) ? su : QString();
    g.stressUnit = stressUnits().count(tu) ? tu : QString();
    return g;
}

std::optional<ReferenceCurve> readReferenceCurve(const QString &path, const QString &series,
                                                 const QString &strainColumn,
                                                 const QString &strainUnit,
                                                 const QString &stressColumn,
                                                 const QString &stressUnit, QString *error,
                                                 const QString &graph)
{
    auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return std::optional<ReferenceCurve>();
    };
    const auto p = parse(path, error);
    if (!p)
        return std::nullopt;
    const auto su = strainUnits().find(strainUnit);
    if (su == strainUnits().end())
        return fail("\"" + strainUnit + "\" is not a strain unit MatterSense reads ("
                    + referenceStrainUnits().join(", ") + ")");
    const auto tu = stressUnits().find(stressUnit);
    if (tu == stressUnits().end())
        return fail("\"" + stressUnit + "\" is not a stress unit MatterSense reads ("
                    + referenceStressUnits().join(", ") + ")");

    // Two graphs may each have a curve of this name: which is meant must be
    // said, never guessed.
    QStringList names, graphs;
    for (const Graph &g : p->graphs) {
        graphs << g.name;
        if (!graph.isEmpty() && g.name != graph)
            continue;
        for (const QJsonValue &v : g.series)
            names << v.toObject().value("name").toString();
    }
    if (!graph.isEmpty() && !graphs.contains(graph))
        return fail("the file has no graph named \"" + graph + "\"; it has: " + graphs.join(", "));
    if (names.count(series) > 1 && graph.isEmpty() && p->graphs.size() > 1)
        return fail("more than one of the file's graphs has a curve named \"" + series
                    + "\"; say which graph: " + graphs.join(", "));
    for (const Graph &g : p->graphs)
    for (const QJsonValue &v : g.series) {
        const QJsonObject o = v.toObject();
        if (!graph.isEmpty() && g.name != graph)
            continue;
        if (o.value("name").toString() != series)
            continue;
        if (o.contains("relation")) {
            const QJsonObject rel = o.value("relation").toObject();
            return fail("\"" + series + "\" is an error bar (" + rel.value("role").toString()
                        + ") of \"" + rel.value("of").toString() + "\", not a curve");
        }
        ReferenceCurve r;
        r.file = path;
        r.sha256 = p->sha256;
        r.graph = g.name;
        r.series = series;
        r.strainColumn = strainColumn;
        r.strainUnit = strainUnit;
        r.stressColumn = stressColumn;
        r.stressUnit = stressUnit;
        bool hasColumns = false;
        for (const QJsonValue &pv : o.value("points").toArray()) {
            const QJsonObject pt = pv.toObject();
            hasColumns = hasColumns || (pt.contains(strainColumn) && pt.contains(stressColumn));
            const QJsonValue x = pt.value(strainColumn), y = pt.value(stressColumn);
            if (!x.isDouble() || !y.isDouble())
                continue;  // a gap stays a gap
            r.strain.push_back(x.toDouble() * su->second);
            r.stress.push_back(y.toDouble() * tu->second);
        }
        if (!hasColumns)
            return fail("\"" + series + "\" has no columns \"" + strainColumn + "\" and \""
                        + stressColumn + "\"");
        if (r.strain.size() < 2)
            return fail("\"" + series + "\" has fewer than two points with both values");
        return r;
    }
    return fail("the file has no series named \"" + series + "\"; it has: " + names.join(", "));
}

} // namespace ms::core
