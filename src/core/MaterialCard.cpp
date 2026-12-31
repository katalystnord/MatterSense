#include "core/MaterialCard.h"

#include "core/ApplicationInfo.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace ms::core {

namespace {

const QString kGeneral = QStringLiteral("General");
const QString kLinearElastic = QStringLiteral("LinearElastic");
const QString kArrays = QStringLiteral("IsotropicLinearElasticArrays");
const QString kElasticKey = QStringLiteral("ElasticProperties");
const QString kPlasticKey = QStringLiteral("PlasticCurve");
const QString kBlock = QStringLiteral("# MatterSense material card, version 1");
const QString kPlasticUnits =
    QStringLiteral("Units: MPa (N/mm2) and true plastic strain, for a model in mm, N, s.");
const QString kMaterialUnits =
    QStringLiteral("Units: mm, N, s, tonnes, kelvin. Stress in MPa. For a model in the same units.");

// FreeCAD's own ids of its models.
const std::map<QString, QString> &modelIds()
{
    static const std::map<QString, QString> ids{
        {"Father", "9cdda8b6-b606-4778-8f13-3934d8668e67"},
        {"MaterialStandard", "1e2c0088-904a-4537-925f-64064c07d700"},
        {"LinearElastic", "7b561d1d-fb9b-44f6-9da9-56a4f74d7536"},
        {"OrthotropicLinearElastic", "b19ccc6b-a431-418e-91c2-0ac8c649d146"},
        {"IsotropicLinearElasticArrays", "2afbba4b-55c0-4c4a-a6dc-4f5716cc5571"},
        {"Hardness", "3d1a6141-d032-4d82-8bb5-a8f339fff8ad"},
        {"Toughness", "5bd8188b-2e72-4891-b9fb-7c5abc62ff2d"},
        {"Thermal", "9959d007-a970-4ea7-bae4-3eb1b8b883c7"},
        {"Electromagnetic", "b2eb5f48-74b3-4193-9fbb-948674f427f3"},
        {"Fluid", "1ae66d8c-1ba1-4211-ad12-b9917573b202"},
    };
    return ids;
}

std::vector<CardProperty> makeProperties()
{
    const std::vector<CardUnit> none, percent{{"%", 0.01}};
    const std::vector<CardUnit> modulus{{"GPa", 1e9}, {"MPa", 1e6}, {"kPa", 1e3}, {"Pa", 1},
                                        {"psi", 6894.757293168}, {"ksi", 6894757.293168}};
    const std::vector<CardUnit> strength{{"MPa", 1e6}, {"GPa", 1e9}, {"kPa", 1e3}, {"Pa", 1},
                                         {"psi", 6894.757293168}, {"ksi", 6894757.293168}};
    const std::vector<CardUnit> density{{"kg/m^3", 1}, {"g/cm^3", 1e3}, {"lb/in^3", 27679.904710203}};
    const std::vector<CardUnit> kelvin{{"°C", 1, 273.15}, {"K", 1}};

    std::vector<CardProperty> p;
    auto words = [&](const char *key, const char *label, const char *group, const char *model) {
        CardProperty c;
        c.key = key;
        c.label = QString::fromUtf8(label);
        c.group = group;
        c.model = model;
        c.text = true;
        p.push_back(c);
    };
    enum Limit { Any, Positive, NotNegative };
    auto number = [&](const char *key, const char *label, const char *group, const char *model,
                      const std::vector<CardUnit> &units, Limit limit) -> CardProperty & {
        CardProperty c;
        c.key = key;
        c.label = QString::fromUtf8(label);
        c.group = group;
        c.model = model;
        c.units = units;
        if (limit == Positive)
            c.above = 0.0;
        if (limit == NotNegative)
            c.least = 0.0;
        p.push_back(c);
        return p.back();
    };
    // FreeCAD keeps these as bare numbers: strains in percent.
    auto bare = [](CardProperty &c) -> CardProperty & {
        c.unitInFile = false;
        return c;
    };

    words("Name", "Name", "General", "General");
    words("Description", "Description", "General", "General");

    const char *me = "Mechanical", *le = "LinearElastic";
    number("YoungsModulus", "Stiffness (E-modulus)", me, le, modulus, Positive);
    {
        CardProperty &c = number("PoissonRatio", "Poisson's ratio", me, le, none, Any);
        c.above = -1.0;
        c.below = 0.5;
    }
    number("Density", "Density", me, le, density, Positive);
    number("YieldStrength", "Yield strength", me, le, strength, Positive);
    number("UltimateTensileStrength", "Tensile strength", me, le, strength, Positive);
    number("CompressiveStrength", "Compressive strength", me, le, strength, Positive);
    number("FlexuralStrength", "Bending strength", me, "", strength, Positive);
    number("FractureStrength", "Strength at break", me, le, strength, Positive);
    bare(number("Elongation", "Elongation at break", me, le, percent, NotNegative));
    bare(number("YieldStrain", "Strain at yield", me, le, percent, NotNegative));
    bare(number("UltimateStrain", "Strain at maximum stress", me, le, percent, NotNegative));
    bare(number("ReductionOfArea", "Reduction of area", me, le, percent, NotNegative)).most = 1.0;
    number("ShearModulus", "Shear modulus", me, le, modulus, Positive);
    number("BulkModulus", "Bulk modulus", me, le, modulus, Positive);
    bare(number("FractureToughness", "Fracture toughness", me, le, {{"MPa*m^0.5", 1e6}}, Positive));
    number("ImpactCharpy", "Charpy impact energy", me, "Toughness", {{"J", 1}}, NotNegative);
    number("NotchTensileStrength", "Notch tensile strength", me, "Toughness", strength, Positive);
    number("Hardness", "Hardness", me, "Hardness", none, Positive);
    words("HardnessUnits", "Hardness scale, such as HV", me, "Hardness");
    {
        CardProperty &c = number("AngleOfFriction", "Angle of friction", me, le, {{"deg", 1}}, NotNegative);
        c.below = 90.0;
    }
    {
        CardProperty &c = number("Damping", "Damping ratio", me, "", none, NotNegative);
        c.below = 1.0;
    }

    const char *dir = "By direction", *ort = "OrthotropicLinearElastic";
    number("YoungsModulusX", "Stiffness X", dir, ort, modulus, Positive);
    number("YoungsModulusY", "Stiffness Y", dir, ort, modulus, Positive);
    number("YoungsModulusZ", "Stiffness Z", dir, ort, modulus, Positive);
    number("PoissonRatioXY", "Poisson's ratio XY", dir, ort, none, Any);
    number("PoissonRatioXZ", "Poisson's ratio XZ", dir, ort, none, Any);
    number("PoissonRatioYZ", "Poisson's ratio YZ", dir, ort, none, Any);
    number("ShearModulusXY", "Shear modulus XY", dir, ort, modulus, Positive);
    number("ShearModulusXZ", "Shear modulus XZ", dir, ort, modulus, Positive);
    number("ShearModulusYZ", "Shear modulus YZ", dir, ort, modulus, Positive);

    const char *th = "Thermal";
    number("ThermalConductivity", "Thermal conductivity", th, th, {{"W/m/K", 1}}, Positive);
    number("SpecificHeat", "Specific heat", th, th, {{"J/kg/K", 1}, {"kJ/kg/K", 1e3}}, Positive);
    number("ThermalExpansionCoefficient", "Thermal expansion", th, th,
           {{"µm/m/K", 1e-6}, {"m/m/K", 1}, {"1/K", 1}}, Any);
    number("ThermalExpansionReferenceTemperature", "Expansion is counted from", th, th, kelvin, NotNegative);
    number("GlassTransition", "Glass transition", th, "", kelvin, NotNegative);

    const char *el = "Electric and magnetic", *em = "Electromagnetic";
    number("ElectricalConductivity", "Electrical conductivity", el, em,
           {{"MS/m", 1e6}, {"kS/m", 1e3}, {"S/m", 1}}, NotNegative);
    number("RelativePermittivity", "Relative permittivity", el, em, none, Positive);
    number("RelativePermeability", "Relative permeability", el, em, none, Positive);

    const char *fl = "Fluid";
    number("DynamicViscosity", "Dynamic viscosity", fl, fl, {{"Pa*s", 1}, {"mPa*s", 1e-3, 0, "g/m/s"}, {"kg/m/s", 1}}, NotNegative);
    number("KinematicViscosity", "Kinematic viscosity", fl, fl, {{"mm^2/s", 1e-6}, {"m^2/s", 1}}, NotNegative);
    number("PrandtlNumber", "Prandtl number", fl, fl, none, Positive);

    words("Father", "Kind, such as Metal", "About", "Father");
    words("KindOfMaterial", "Condition", "About", "MaterialStandard");
    words("MaterialNumber", "Material number", "About", "MaterialStandard");
    words("StandardCode", "Standard", "About", "MaterialStandard");
    words("Author", "Author", "About", "General");
    words("License", "License", "About", "General");
    words("ReferenceSource", "Reference", "About", "General");
    words("SourceURL", "Web address", "About", "General");
    return p;
}

QString num(double v) { return QString::number(v, 'g', 8); }

std::optional<double> toNumber(QString t)
{
    t = t.trimmed();
    if (t.count(',') == 1 && !t.contains('.'))
        t.replace(',', '.');
    static const QRegularExpression form(R"(^[-+]?(\d+\.?\d*|\.\d+)([eE][-+]?\d+)?$)");
    bool ok = false;
    const double v = t.toDouble(&ok);
    return ok && std::isfinite(v) && form.match(t).hasMatch() ? std::optional(v) : std::nullopt;
}

// A unit as people and FreeCAD write it, in this program's spelling.
QString plainUnit(QString u)
{
    u.remove(' ');
    u.replace(QChar(0x03bc), QChar(0x00b5)).replace(QChar(0x00b7), '*').replace("**", "^");
    u.replace(QChar(0x00b2), "^2").replace(QChar(0x00b3), "^3");
    static const QRegularExpression power("m([23])(?=$|/)");
    u.replace(power, "m^\\1");
    if (u.startsWith("Kg"))
        u[0] = 'k';
    static const std::map<QString, QString> same{
        {"N/mm^2", "MPa"},       {"C", "°C"},           {"degC", "°C"},
        {"W/(m*K)", "W/m/K"},    {"W/m*K", "W/m/K"},    {"J/(kg*K)", "J/kg/K"},
        {"kJ/(kg*K)", "kJ/kg/K"}, {"um/m/K", "µm/m/K"}, {"µm/(m*K)", "µm/m/K"},
        {"Pas", "Pa*s"},         {"kg/(m*s)", "kg/m/s"}, {"g/m/s", "mPa*s"}, {"°", "deg"}};
    const auto it = same.find(u);
    return it == same.end() ? u : it->second;
}

const CardUnit *unitOf(const CardProperty &p, const QString &unit)
{
    for (const CardUnit &u : p.units)
        if (u.name == unit)
            return &u;
    return nullptr;
}

// The words of a file or of a user, on one line of the comment block.
QString oneLine(const QString &s) { return s.simplified(); }

CardValue understand(const CardProperty &p, const QString &text)
{
    CardValue v;
    v.value = text;
    if (p.text)
        return v;
    static const QRegularExpression form(R"(^\s*([-+]?[\d.]+(?:[eE][-+]?\d+)?)\s*(.*?)\s*$)");
    const auto m = form.match(text);
    v.understood = false;
    if (!m.hasMatch())
        return v;
    QString unit = plainUnit(m.captured(2));
    if (unit.isEmpty() && !p.unitInFile)
        unit = p.units.front().name;
    if (p.units.empty() ? !unit.isEmpty() : !unitOf(p, unit))
        return v;
    if (!cardProblem(p, m.captured(1), unit).isEmpty())
        return v;
    return {m.captured(1), unit, {}, true};
}

// A value as the file has it.
QString inFile(const CardProperty &p, const CardValue &v)
{
    if (p.text || !v.understood || p.units.empty() || !p.unitInFile)
        return v.value;
    const CardUnit *u = unitOf(p, v.unit);
    if (u && u->offset != 0)
        return num(toNumber(v.value).value_or(0) * u->factor + u->offset) + " K";
    return v.value + " " + (u && !u->inFile.isEmpty() ? u->inFile : v.unit);
}

// --- YAML -----------------------------------------------------------------------

QString qs(const YAML::Node &n) { return QString::fromStdString(n.Scalar()); }

QString quoted(QString s)
{
    s.replace('\\', "\\\\").replace('"', "\\\"").replace('\n', "\\n").replace('\t', "\\t").remove('\r');
    return "\"" + s + "\"";
}

QString keyText(const QString &k)
{
    static const QRegularExpression plain("^[A-Za-z][A-Za-z0-9_ .-]*$");
    return plain.match(k).hasMatch() && !k.endsWith(' ') ? k : quoted(k);
}

QString flow(const YAML::Node &n)
{
    QStringList parts;
    if (n.IsSequence()) {
        for (const auto &c : n)
            parts << flow(c);
        return "[" + parts.join(", ") + "]";
    }
    if (n.IsMap()) {
        for (const auto &c : n)
            parts << quoted(qs(c.first)) + ": " + flow(c.second);
        return "{" + parts.join(", ") + "}";
    }
    return n.IsNull() ? QStringLiteral("null") : quoted(qs(n));
}

void block(const YAML::Node &map, int indent, QString &out)
{
    const QString pad(indent, ' ');
    for (const auto &c : map) {
        out += pad + keyText(qs(c.first)) + ":";
        const YAML::Node v = c.second;
        if (v.IsMap() && v.size() > 0) {
            out += "\n";
            block(v, indent + 2, out);
        } else if (v.IsSequence() && v.size() > 0) {
            out += "\n";
            for (const auto &item : v)
                out += pad + "  - " + flow(item) + "\n";
        } else if (v.IsNull()) {
            out += "\n";
        } else {
            out += " " + flow(v) + "\n";
        }
    }
}

std::string ss(const QString &s) { return s.toStdString(); }

// The rows of a FreeCAD 2D array: one list of lists, inside a list or not.
std::vector<QStringList> rowsOf(const YAML::Node &n)
{
    std::vector<QStringList> rows;
    if (!n || !n.IsSequence())
        return rows;
    for (const auto &c : n) {
        if (!c.IsSequence())
            return {};
        if (c.size() > 0 && c[0].IsSequence()) {
            for (const QStringList &r : rowsOf(c))
                rows.push_back(r);
            continue;
        }
        QStringList r;
        for (const auto &cell : c)
            r << (cell.IsScalar() ? qs(cell) : QString());
        rows.push_back(r);
    }
    return rows;
}

std::optional<double> cellSi(const QString &key, const QString &text)
{
    const CardProperty *p = cardProperty(key);
    const CardValue v = understand(*p, text);
    if (!v.understood || text.trimmed().isEmpty())
        return std::nullopt;
    const CardUnit *u = unitOf(*p, v.unit);
    return *toNumber(v.value) * (u ? u->factor : 1) + (u ? u->offset : 0);
}

QString sourceText(const CardSource &s)
{
    if (s.empty())
        return {};
    const QString text = oneLine(s.text);
    return ": " + (s.kind.isEmpty() ? QStringLiteral("note") : s.kind) + (text.isEmpty() ? QString() : "; " + text);
}

// The cells of a typed or pasted row: semicolons, tabs, commas or spaces
// between them. A comma alone in a number is its decimal mark when
// something else stands between the cells.
QStringList cellsOf(const QString &l)
{
    static const QRegularExpression comma(R"(,\s|,.*,|^[^\s,]+,[^\s,]+$)"), space(R"(\s+)");
    QStringList cells = l.contains(';')                 ? l.split(';')
                        : l.contains('\t')              ? l.split('\t')
                        : comma.match(l).hasMatch()     ? l.split(',')
                                                        : l.split(space);
    for (QString &c : cells)
        c = c.trimmed();
    cells.removeAll(QString());
    return cells;
}

bool ownFile(const QString &path, const QString &mark)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) && f.readAll().contains(mark.toUtf8());
}

double at(const MaterialCard &c, const char *key) { return c.si(key).value_or(0); }

constexpr std::array<const char *, 9> kDirections{
    "YoungsModulusX", "YoungsModulusY", "YoungsModulusZ", "PoissonRatioXY", "PoissonRatioXZ",
    "PoissonRatioYZ", "ShearModulusXY", "ShearModulusXZ", "ShearModulusYZ"};

bool byDirection(const MaterialCard &c)
{
    return std::all_of(kDirections.begin(), kDirections.end(), [&](const char *k) { return c.si(k).has_value(); });
}

} // namespace

const std::vector<CardProperty> &cardProperties()
{
    static const std::vector<CardProperty> all = makeProperties();
    return all;
}

const CardProperty *cardProperty(const QString &key)
{
    for (const CardProperty &p : cardProperties())
        if (p.key == key)
            return &p;
    return nullptr;
}

QString MaterialCard::name() const
{
    const auto it = values.find("Name");
    return it == values.end() ? QString() : it->second.value;
}

std::optional<double> MaterialCard::si(const QString &key) const
{
    const auto it = values.find(key);
    const CardProperty *p = cardProperty(key);
    if (it == values.end() || !p || p->text || !it->second.understood)
        return std::nullopt;
    const auto v = toNumber(it->second.value);
    if (!v)
        return std::nullopt;
    const CardUnit *u = unitOf(*p, it->second.unit);
    return *v * (u ? u->factor : 1) + (u ? u->offset : 0);
}

QString cardProblem(const CardProperty &p, const QString &value, const QString &unit)
{
    if (p.text || value.trimmed().isEmpty())
        return {};
    const auto v = toNumber(value);
    if (!v)
        return QString("%1: \"%2\" is not a number").arg(p.label, value.trimmed());
    const CardUnit *u = p.units.empty() ? nullptr : unitOf(p, unit.isEmpty() ? p.units.front().name : unit);
    if (!p.units.empty() && !u)
        return QString("%1: %2 is not one of its units").arg(p.label, unit);
    const double f = u ? u->factor : 1, o = u ? u->offset : 0;
    const double si = *v * f + o;
    const auto limit = [&](double l) { return num((l - o) / f) + (u ? " " + u->name : QString()); };
    if (p.above && !(si > *p.above))
        return QString("%1 must be above %2").arg(p.label, limit(*p.above));
    if (p.least && !(si >= *p.least))
        return QString("%1 cannot be below %2").arg(p.label, limit(*p.least));
    if (p.below && !(si < *p.below))
        return QString("%1 must be below %2").arg(p.label, limit(*p.below));
    if (p.most && !(si <= *p.most))
        return QString("%1 cannot be above %2").arg(p.label, limit(*p.most));
    return {};
}

QString setCardValue(MaterialCard &card, const QString &key, const QString &value, const QString &unit,
                     const CardSource &source)
{
    const CardProperty *p = cardProperty(key);
    if (!p)
        return QString("there is no property named %1").arg(key);
    if (value.trimmed().isEmpty()) {
        card.values.erase(key);
        return {};
    }
    if (const QString why = cardProblem(*p, value, unit); !why.isEmpty())
        return why;
    CardValue v;
    v.value = value.trimmed();
    if (!p->text) {
        if (!v.value.contains('.'))
            v.value.replace(',', '.');
        v.unit = p->units.empty() ? QString() : unit.isEmpty() ? p->units.front().name : unit;
    }
    v.source = source;
    card.values[key] = v;
    return {};
}

CardOrError parseCard(const QByteArray &yaml)
{
    YAML::Node root;
    try {
        root = YAML::Load(yaml.toStdString());
    } catch (const YAML::Exception &e) {
        return {std::nullopt, QString("it is not a FreeCAD material card: %1").arg(QString::fromUtf8(e.what()))};
    }
    if (!root.IsMap() || (!root["General"] && !root["Models"]))
        return {std::nullopt, "it is not a FreeCAD material card: it has neither General nor Models"};

    MaterialCard c;
    c.original = yaml;
    const auto take = [&](const YAML::Node &map, const QString &model) {
        if (!map || !map.IsMap())
            return;
        for (const auto &e : map) {
            if (!e.first.IsScalar() || !e.second.IsScalar())
                continue;
            const QString key = qs(e.first);
            const CardProperty *p = cardProperty(key);
            const QString text = qs(e.second);
            if (!p || p->model.isEmpty() || (p->model == kGeneral) != (model == kGeneral) || text.trimmed().isEmpty()
                || c.values.count(key))
                continue;
            c.values[key] = understand(*p, text);
        }
    };
    if (const YAML::Node g = root["General"]; g && g.IsMap()) {
        take(g, kGeneral);
        if (g["UUID"] && g["UUID"].IsScalar())
            c.uuid = qs(g["UUID"]);
    }
    if (const YAML::Node models = root["Models"]; models && models.IsMap()) {
        for (const auto &m : models)
            take(m.second, qs(m.first));
        if (const YAML::Node a = models[ss(kArrays)]; a && a.IsMap())
            for (const QStringList &r : rowsOf(a[ss(kElasticKey)])) {
                if (r.size() < 5)
                    continue;
                const auto T = cellSi("GlassTransition", r[0]);   // any temperature
                const auto E = cellSi("YoungsModulus", r[4]);
                if (T && E)
                    c.elastic.push_back({*T, *E, cellSi("PoissonRatio", r[2])});
            }
    }

    // The comment block: sources, and the values FreeCAD has no field for.
    static const QRegularExpression line(R"(^#   (\w+)(?: = ([^:]*))?(?:: (\w+)(?:; (.*))?)?$)");
    bool inside = false;
    for (const QString &l : QString::fromUtf8(yaml).split('\n')) {
        const QString t = l.endsWith('\r') ? l.chopped(1) : l;
        if (t == kBlock) {
            inside = true;
            continue;
        }
        if (!inside)
            continue;
        if (!t.startsWith("#   "))
            break;
        const auto m = line.match(t);
        if (!m.hasMatch())
            continue;
        const QString key = m.captured(1);
        const CardSource source{m.captured(3), m.captured(4)};
        const CardProperty *p = cardProperty(key);
        if (key == kPlasticKey)
            c.plasticSource = source;
        else if (key == kElasticKey)
            c.elasticSource = source;
        else if (p && p->model.isEmpty() && m.hasCaptured(2))
            c.values[key] = understand(*p, m.captured(2));
        if (const auto it = c.values.find(key); it != c.values.end())
            it->second.source = source;
    }
    return {c, {}};
}

CardOrError readCard(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {std::nullopt, QString("cannot open %1").arg(path)};
    CardOrError r = parseCard(f.readAll());
    if (!r.card) {
        r.error = QString("%1 was not opened: %2").arg(QFileInfo(path).fileName(), r.error);
        return r;
    }
    QFile curve(QFileInfo(path).absolutePath() + "/" + QFileInfo(path).completeBaseName() + "-plastic.inp");
    if (curve.open(QIODevice::ReadOnly))
        if (Hardening h = parsePlastic(QString::fromUtf8(curve.readAll())); h.error.isEmpty())
            r.card->plastic = h;
    return r;
}

QString writeCard(const MaterialCard &card)
{
    YAML::Node root;
    if (!card.original.isEmpty())
        root = YAML::Load(card.original.toStdString());

    // Comments that were at the top of the file and are not this program's.
    QStringList comments;
    bool inside = false;
    for (const QString &l : QString::fromUtf8(card.original).split('\n')) {
        const QString t = l.trimmed();
        if (t.isEmpty() || t.endsWith("---"))
            continue;
        if (!t.startsWith('#'))
            break;
        if (t == kBlock)
            inside = true;
        else if (!inside || !t.startsWith("#   ")) {
            inside = false;
            comments << t;
        }
    }

    YAML::Node general = root["General"];
    if (!general.IsMap())
        root["General"] = general = YAML::Node(YAML::NodeType::Map);
    general["UUID"] = ss(card.uuid.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : card.uuid);
    YAML::Node models = root["Models"];
    if (!models.IsMap())
        models = YAML::Node(YAML::NodeType::Map);

    // FreeCAD shows a card by its name, so it always has one.
    if (card.name().isEmpty())
        general["Name"] = "MatterSense material";

    const auto modelNode = [&](const QString &name) {
        YAML::Node m = models[ss(name)];
        if (!m.IsMap()) {
            m = YAML::Node(YAML::NodeType::Map);
            m["UUID"] = ss(modelIds().at(name));
            models[ss(name)] = m;
        }
        return m;
    };

    QStringList ours;
    for (const CardProperty &p : cardProperties()) {
        const auto it = card.values.find(p.key);
        const bool given = it != card.values.end();
        const std::string key = ss(p.key);
        if (p.model.isEmpty()) {
            if (given)
                ours << "#   " + p.key + " = " + oneLine(inFile(p, it->second)) + sourceText(it->second.source);
            continue;
        }
        if (given && !it->second.source.empty())
            ours << "#   " + p.key + sourceText(it->second.source);
        if (p.model == kGeneral) {
            if (given)
                general[key] = ss(it->second.value);
            else if (p.key != "Name")
                general.remove(key);
            continue;
        }
        // Wherever the opened card had it; otherwise in FreeCAD's model for it.
        bool placed = false;
        for (const auto &m : models) {
            YAML::Node node = m.second;
            if (!node.IsMap() || !node[key])
                continue;
            if (given)
                node[key] = ss(inFile(p, it->second));
            else
                node.remove(key);
            placed = true;
        }
        if (given && !placed)
            modelNode(p.model)[key] = ss(inFile(p, it->second));
    }

    // Stiffness by temperature. An unchanged table is left as it was: the
    // file may hold columns not shown here.
    bool same = false;
    if (!card.original.isEmpty())
        if (const CardOrError was = parseCard(card.original); was.card)
            same = was.card->elastic.size() == card.elastic.size()
                   && std::equal(card.elastic.begin(), card.elastic.end(), was.card->elastic.begin(),
                                 [](const CardAtTemperature &a, const CardAtTemperature &b) {
                                     return a.kelvin == b.kelvin && a.youngsModulus == b.youngsModulus
                                            && a.poissonRatio == b.poissonRatio;
                                 });
    if (!same && !card.elastic.empty()) {
        YAML::Node table;
        for (const CardAtTemperature &r : card.elastic) {
            YAML::Node row;
            row.push_back(ss(num(r.kelvin) + " K"));
            row.push_back("");
            row.push_back(ss(r.poissonRatio ? num(*r.poissonRatio) : QString()));
            row.push_back("");
            row.push_back(ss(num(r.youngsModulus * 1e-6) + " MPa"));
            table.push_back(row);
        }
        YAML::Node list;
        list.push_back(table);
        modelNode(kArrays)[ss(kElasticKey)] = list;
    } else if (!same) {
        if (YAML::Node m = models[ss(kArrays)]; m.IsMap())
            m.remove(ss(kElasticKey));
    }
    if (!card.elastic.empty() && !card.elasticSource.empty())
        ours << "#   " + kElasticKey + sourceText(card.elasticSource);
    if (!card.plastic.points.empty() && !card.plasticSource.empty())
        ours << "#   " + kPlasticKey + sourceText(card.plasticSource);

    // A model of FreeCAD's with nothing left in it says nothing.
    YAML::Node kept(YAML::NodeType::Map);
    for (const auto &m : models)
        if (!(modelIds().count(qs(m.first)) && m.second.IsMap() && m.second.size() == 1 && m.second["UUID"]))
            kept[m.first] = m.second;
    if (kept.size() > 0)
        root["Models"] = kept;
    else
        root.remove("Models");

    QString out = "---\n";
    if (!comments.isEmpty())
        out += comments.join('\n') + "\n";
    out += kBlock + "\n";
    if (!ours.isEmpty())
        out += ours.join('\n') + "\n";
    block(root, 0, out);
    return out;
}

Hardening parsePlastic(const QString &text)
{
    Hardening h;
    const auto fail = [&](const QString &why) {
        h.points.clear();
        h.error = why;
        return h;
    };
    const bool keywords = text.contains("*PLASTIC", Qt::CaseInsensitive);
    bool reading = !keywords;
    int row = 0;
    for (const QString &raw : text.split('\n')) {
        ++row;
        QString l = raw.trimmed();
        if (l.startsWith("**")) {
            const QString note = l.mid(2).trimmed();
            if (!note.isEmpty() && note != kPlasticUnits)
                h.notes << note;
            continue;
        }
        if (l.isEmpty() || l.startsWith('#'))
            continue;
        if (l.startsWith('*')) {
            reading = l.startsWith("*PLASTIC", Qt::CaseInsensitive);
            continue;
        }
        if (!reading)
            continue;
        const QStringList cells = cellsOf(l);
        const auto s = cells.size() >= 2 ? toNumber(cells[0]) : std::nullopt;
        const auto e = cells.size() >= 2 ? toNumber(cells[1]) : std::nullopt;
        if (!s && !e && h.points.empty())
            continue;  // a heading
        if (!s || !e)
            return fail(QString("line %1 is not a stress and a plastic strain: %2").arg(row).arg(l));
        if (cells.size() > 2 && toNumber(cells[2]))
            return fail("the curve depends on temperature, and the card holds one curve");
        if (h.points.empty() && *e != 0)
            return fail("the first plastic strain must be 0: the stress where yielding starts");
        if (!(*s > 0))
            return fail(QString("line %1: the stress must be above 0").arg(row));
        if (!h.points.empty() && !(*e > h.points.back().plasticStrain))
            return fail(QString("line %1: the plastic strain must rise from line to line").arg(row));
        if (!h.points.empty() && *s * 1e6 < h.points.back().trueStress)
            return fail(QString("line %1: the stress may not fall").arg(row));
        h.points.push_back({*s * 1e6, *e});
    }
    if (h.points.size() < 2)
        return fail("a plastic curve needs at least two rows of stress (MPa) and true plastic strain");
    return h;
}

ElasticRows parseElastic(const QString &text)
{
    ElasticRows out;
    int row = 0;
    for (const QString &raw : text.split('\n')) {
        ++row;
        const QString l = raw.trimmed();
        if (l.isEmpty() || l.startsWith('#'))
            continue;
        const QStringList cells = cellsOf(l);
        const auto T = cells.size() >= 2 ? toNumber(cells[0]) : std::nullopt;
        const auto E = cells.size() >= 2 ? toNumber(cells[1]) : std::nullopt;
        const auto nu = cells.size() >= 3 ? toNumber(cells[2]) : std::nullopt;
        if (!T && !E && out.rows.empty())
            continue;  // a heading
        QString why;
        if (!T || !E || (cells.size() >= 3 && !nu))
            why = "is not a temperature and a stiffness";
        else if (*T < -273.15)
            why = "is below absolute zero";
        else if (!(*E > 0))
            why = "has a stiffness that is not above 0";
        else if (nu && !(*nu > -1 && *nu < 0.5))
            why = "has a Poisson's ratio that is not between -1 and 0.5";
        if (!why.isEmpty())
            return {{}, QString("line %1 %2: %3").arg(row).arg(why, l)};
        out.rows.push_back({*T + 273.15, *E * 1e9, nu});
    }
    std::sort(out.rows.begin(), out.rows.end(), [](const auto &a, const auto &b) { return a.kelvin < b.kelvin; });
    for (std::size_t i = 1; i < out.rows.size(); ++i)
        if (out.rows[i].kelvin == out.rows[i - 1].kelvin)
            return {{}, QString("%1 °C is there twice").arg(num(out.rows[i].kelvin - 273.15))};
    return out;
}

QString calculixMaterial(const MaterialCard &card, QString *error)
{
    const auto E = card.si("YoungsModulus"), nu = card.si("PoissonRatio");
    const bool directions = byDirection(card);
    if (!directions && !((E || !card.elastic.empty()) && nu)) {
        if (error)
            *error = !nu ? "CalculiX needs Poisson's ratio with the stiffness" : "CalculiX needs the stiffness";
        return {};
    }
    if (error)
        error->clear();

    QString name = card.name().normalized(QString::NormalizationForm_KD);
    static const QRegularExpression marks("\\p{M}+"), other("[^A-Za-z0-9_-]+"), ends("^_+|_+$");
    name.remove(marks).replace(other, "_").remove(ends);
    if (name.isEmpty() || !name[0].isLetter())
        name.prepend("M_");

    QString out = "** " + oneLine(card.name()) + "\n** Written by MatterSense " + applicationVersion() + "\n** "
                  + kMaterialUnits + "\n";
    for (const CardProperty &p : cardProperties()) {
        const auto it = card.values.find(p.key);
        if (it == card.values.end() || p.text)
            continue;
        if (!it->second.source.empty() || p.model.isEmpty())
            out += "** " + p.label + " " + oneLine(inFile(p, it->second)) + sourceText(it->second.source) + "\n";
    }
    if (!card.plastic.points.empty() && !card.plasticSource.empty())
        out += "** Plastic curve" + sourceText(card.plasticSource) + "\n";

    out += "*MATERIAL, NAME=" + name.left(80) + "\n";
    if (directions) {
        QStringList n;
        for (std::size_t i = 0; i < kDirections.size(); ++i)
            n << num(at(card, kDirections[i]) * (i >= 3 && i < 6 ? 1 : 1e-6));
        out += "*ELASTIC, TYPE=ENGINEERING CONSTANTS\n" + n.mid(0, 8).join(", ") + ",\n" + n[8] + "\n";
    } else if (card.elastic.empty()) {
        out += "*ELASTIC\n" + num(*E * 1e-6) + ", " + num(*nu) + "\n";
    } else {
        out += "*ELASTIC\n";
        std::vector<CardAtTemperature> rows = card.elastic;
        std::sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) { return a.kelvin < b.kelvin; });
        for (const CardAtTemperature &r : rows)
            out += num(r.youngsModulus * 1e-6) + ", " + num(r.poissonRatio.value_or(*nu)) + ", " + num(r.kelvin) + "\n";
    }
    if (const auto v = card.si("Density"))
        out += "*DENSITY\n" + num(*v * 1e-12) + "\n";
    if (!card.plastic.points.empty()) {
        if (directions)
            out += "** The plastic curve is left out: CalculiX has none for stiffness by direction.\n";
        else
            out += "*PLASTIC\n" + yieldPoints(card.plastic).join('\n') + "\n";
    }
    if (const auto v = card.si("ThermalExpansionCoefficient")) {
        const auto zero = card.si("ThermalExpansionReferenceTemperature");
        out += "*EXPANSION" + (zero ? ", ZERO=" + num(*zero) : QString()) + "\n" + num(*v) + "\n";
    }
    if (const auto v = card.si("ThermalConductivity"))
        out += "*CONDUCTIVITY\n" + num(*v) + "\n";
    if (const auto v = card.si("SpecificHeat"))
        out += "*SPECIFIC HEAT\n" + num(*v * 1e6) + "\n";
    return out;
}

QString cardReadiness(const MaterialCard &card)
{
    QStringList ready, needs;
    const auto has = [&](const char *k) { return card.si(k).has_value(); };
    const bool E = has("YoungsModulus") || !card.elastic.empty(), nu = has("PoissonRatio");
    const bool strength = (E && nu) || byDirection(card);
    if (strength)
        ready << "strength";
    else
        needs << (!E && !nu ? "Strength needs stiffness and Poisson's ratio."
                  : E       ? "Strength needs Poisson's ratio."
                            : "Strength needs stiffness.");
    if (strength && !card.plastic.points.empty() && !byDirection(card))
        ready << "permanent bending";
    if (!has("Density"))
        needs << "Vibration needs density.";
    else if (strength)
        ready << "vibration";
    if (strength && has("ThermalExpansionCoefficient"))
        ready << "thermal stress";
    if (has("ThermalConductivity"))
        ready << (has("SpecificHeat") && has("Density") ? "heat over time" : "steady heat");
    else
        needs << "Heat needs conductivity.";
    if (has("ElectricalConductivity"))
        ready << "electric current";
    if (has("RelativePermeability"))
        ready << "magnetism";
    if (has("KinematicViscosity") || (has("DynamicViscosity") && has("Density")))
        ready << "flow";
    QString out;
    if (ready.size() == 1)
        out = "Ready for " + ready.first() + ".";
    else if (!ready.isEmpty())
        out = "Ready for " + ready.mid(0, ready.size() - 1).join(", ") + " and " + ready.last() + ".";
    if (!needs.isEmpty())
        out += (out.isEmpty() ? "" : " ") + needs.join(' ');
    return out;
}

QStringList cardDoubts(const MaterialCard &card)
{
    QStringList out;
    const auto E = card.si("YoungsModulus"), nu = card.si("PoissonRatio");
    const auto compare = [&](const char *key, double expected) {
        const auto v = card.si(key);
        if (v && std::fabs(*v / expected - 1) > 0.03)
            out << QString("%1 is %2 GPa; the stiffness and Poisson's ratio give %3 GPa.")
                       .arg(cardProperty(key)->label, QString::number(*v * 1e-9, 'g', 3),
                            QString::number(expected * 1e-9, 'g', 3));
    };
    if (E && nu) {
        compare("ShearModulus", *E / (2 * (1 + *nu)));
        compare("BulkModulus", *E / (3 * (1 - 2 * *nu)));
    }
    const auto y = card.si("YieldStrength"), m = card.si("UltimateTensileStrength");
    if (y && m && *y > *m)
        out << "The yield strength is above the tensile strength.";
    return out;
}

TakenFromTest takeFromTest(const Analysis &a, const Specimen &s, const Fixture &f, std::optional<double> poisson)
{
    TakenFromTest t;
    const QJsonObject src = a.doc.value("source").toObject();
    const bool to = a.doc.value("conformity").toObject().value("status").toString() == "to-standard";
    const QString how = (a.profile.designation.isEmpty() ? a.profile.title : a.profile.designation)
                        + (to ? " (to the standard)" : " (aligned)") + ", from "
                        + QFileInfo(src.value("path").toString()).fileName() + " (SHA-256 "
                        + src.value("sha256").toString().left(12) + ")";
    const auto put = [&](const char *key, const QString &id, const QString &also = {}) {
        const auto r = reported(a, id);
        const CardProperty *p = cardProperty(key);
        if (!r || !cardProblem(*p, r->first, r->second).isEmpty())
            return;
        t.values[key] = {r->first, r->second,
                         {"measured", id + " by " + how + (also.isEmpty() ? QString() : "; " + also)}, true};
    };
    // The first determined result of these quantities.
    const auto byQuantity = [&](const QStringList &quantities) -> const ProfileResult * {
        for (const QString &q : quantities)
            for (const ProfileResult &pr : a.profile.results)
                if (pr.quantity == q && reported(a, pr.id))
                    return &pr;
        return nullptr;
    };
    const auto putFirst = [&](const char *key, const QStringList &quantities, const QString &also = {}) {
        if (const ProfileResult *pr = byQuantity(quantities))
            put(key, pr->id, also);
    };

    if (a.profile.mode == "tension") {
        putFirst("YoungsModulus", {"E"});
        if (const ProfileResult *y = initialYield(a))
            put("YieldStrength", y->id);
        putFirst("UltimateTensileStrength", {"Rm"});
        putFirst("UltimateStrain", {"Agt"});
        putFirst("FractureStrength", {"Rb"});
        putFirst("Elongation", {"A", "At"});
        Hardening h = hardeningCurve(a);
        if (h.error.isEmpty()) {
            t.plastic = h;
            t.plasticSource = {"measured", "by " + how};
        }
    } else if (a.profile.mode == "compression") {
        putFirst("YoungsModulus", {"modulus"}, "from compression");
        putFirst("CompressiveStrength", {"max-stress", "peak-stress"});
    } else {
        QString also = "from bending";
        const bool isotropic = a.profile.designation.startsWith("ISO 178") && a.profile.fixture == "three-point";
        const ProfileResult *pr = byQuantity({"modulus"});
        const bool can = isotropic && s.thickness && f.span && *f.span > 0;
        if (a.profile.designation.startsWith("ISO 14125"))
            also += "; for this layup and direction";
        else if (can && !poisson)
            also += "; not corrected for shear, no Poisson's ratio on the card";
        putFirst("YoungsModulus", {"modulus"}, also);
        if (can && poisson && pr && t.values.count("YoungsModulus")) {
            // Timoshenko beam, shear coefficient 5/6: r = 12 E h^2 / (10 G L^2).
            const double ratio = *s.thickness / *f.span;
            const double r = 2.4 * (1 + *poisson) * ratio * ratio;
            CardValue &v = t.values["YoungsModulus"];
            const CardUnit *u = unitOf(*cardProperty("YoungsModulus"), v.unit);
            const double raw = a.result.results.at(pr->key.toStdString()).value / u->factor * (1 + r);
            const double step = pr->rounding > 0 ? pr->rounding : 0;
            v.value = num(step > 0 ? std::round(raw / step) * step : raw);
            v.source.text += QString("; corrected for shear by %1 %").arg(QString::number(r * 100, 'g', 2));
        }
        putFirst("FlexuralStrength", {"max-stress"});
    }
    const QString name = !s.material.isEmpty() ? s.material : s.id;
    if (!name.isEmpty())
        t.values["Name"] = {name, {}, {}, true};
    return t;
}

QStringList wouldReplace(const MaterialCard &card, const TakenFromTest &taken)
{
    QStringList out;
    for (const auto &[key, v] : taken.values) {
        const auto it = card.values.find(key);
        if (key != "Name" && it != card.values.end() && (it->second.value != v.value || it->second.unit != v.unit))
            out << key;
    }
    if (!taken.plastic.points.empty() && !card.plastic.points.empty()
        && yieldPoints(taken.plastic) != yieldPoints(card.plastic))
        out << kPlasticKey;
    const auto same = [](const CardAtTemperature &a, const CardAtTemperature &b) {
        return a.kelvin == b.kelvin && a.youngsModulus == b.youngsModulus;
    };
    if (!taken.elastic.empty() && !card.elastic.empty()
        && !std::equal(taken.elastic.begin(), taken.elastic.end(), card.elastic.begin(), card.elastic.end(), same))
        out << kElasticKey;
    return out;
}

void putOnCard(MaterialCard &card, const TakenFromTest &taken, const QStringList &keep)
{
    for (const auto &[key, v] : taken.values)
        if (!keep.contains(key) && !(key == "Name" && card.values.count("Name")))
            card.values[key] = v;
    if (!taken.plastic.points.empty() && !keep.contains(kPlasticKey)) {
        card.plastic = taken.plastic;
        card.plasticSource = taken.plasticSource;
    }
    if (!taken.elastic.empty() && !keep.contains(kElasticKey)) {
        card.elastic = taken.elastic;
        card.elasticSource = taken.elasticSource;
    }
}

CardFiles saveCard(const MaterialCard &card, const QString &base)
{
    CardFiles r;
    const auto write = [&](const QString &path, const QString &text) {
        if (!r.error.isEmpty())
            return;
        QSaveFile f(path);
        const QByteArray bytes = text.toUtf8();
        if (f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size() && f.commit())
            r.written << QFileInfo(path).fileName();
        else
            r.error = QString("cannot write %1: %2").arg(path, f.errorString());
    };
    write(base + ".FCMat", writeCard(card));

    // A file this program wrote beside an earlier version of the card, and
    // that no longer belongs to it, goes; anyone else's stays.
    const QString plastic = base + "-plastic.inp", points = base + "-yieldpoints.txt",
                  material = base + "-material.inp";
    if (!card.plastic.points.empty()) {
        write(points, yieldPoints(card.plastic).join('\n') + "\n");
        write(plastic, calculixPlastic(card.plastic));
    } else if (r.error.isEmpty() && ownFile(plastic, kPlasticUnits)) {
        QFile::remove(plastic);
        QFile::remove(points);
    }
    if (const QString inp = calculixMaterial(card, nullptr); !inp.isEmpty())
        write(material, inp);
    else if (r.error.isEmpty() && ownFile(material, kMaterialUnits))
        QFile::remove(material);
    return r;
}

double waterDensity(double t)
{
    // Tanaka and others, Metrologia 38 (2001) 301: air-free water at 101 325 Pa.
    return 999.974950 * (1 - (t - 3.983035) * (t - 3.983035) * (t + 301.797) / (522528.9 * (t + 69.34881)));
}

std::optional<double> densityByWeighing(double inAir, double inWater, double waterCelsius)
{
    if (!(inAir > 0) || !(inWater >= 0) || !(inWater < inAir) || !(waterCelsius >= 0 && waterCelsius <= 40))
        return std::nullopt;
    return inAir * waterDensity(waterCelsius) / (inAir - inWater);
}

} // namespace ms::core
