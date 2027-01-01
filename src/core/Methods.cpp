#include "core/Methods.h"

#include "core/ApplicationInfo.h"
#include "core/Session.h"

#include <QFileInfo>
#include <QJsonArray>

#include <cmath>

namespace ms::core {

namespace {

using ms::analysis::CurveMethod;

QString num(double v, int digits = 4) { return QString::number(v, 'g', digits); }
QString mm(double si) { return num(si * 1e3) + " mm"; }

// "Young's modulus" is not every profile's word, so the profile's own name:
// "slope of the elastic part (E)".
QString named(const ProfileResult &r)
{
    QString n = r.name;
    if (n.size() > 1 && n[1].isLower())
        n[0] = n[0].toLower();
    return n + " (" + r.id + ")";
}

QString listed(const QStringList &all)
{
    if (all.size() < 2)
        return all.join(QString());
    return all.mid(0, all.size() - 1).join(", ") + " and " + all.back();
}

} // namespace

QString citation()
{
    return "Sandquist, D. (" + QStringLiteral(MS_CITATION_YEAR) + "). MatterSense (version "
           + applicationVersion()
           + ") [Computer software]. Katalyst Nord AB. https://github.com/katalystnord/MatterSense";
}

QString methodsText(const Session &s)
{
    if (!s.analysis())
        return {};
    const Analysis &a = *s.analysis();
    const Profile &p = a.profile;
    const Specimen &sp = s.specimen;
    const bool tension = p.mode == "tension", flexure = p.mode == "flexure";
    const QString method = p.designation.isEmpty() ? "the procedure \"" + p.title + "\"" : p.designation;
    const auto of = [&](const ProfileResult &r) -> const ms::analysis::Determination * {
        const auto it = a.result.results.find(r.key.toStdString());
        return it != a.result.results.end() && it->second.determined ? &it->second : nullptr;
    };

    QStringList t;
    t << QString("The %1 test was analyzed with MatterSense %2 by the method of %3.")
             .arg(tension ? "tensile" : flexure ? (p.fixture == "four-point" ? "four-point bending" : "three-point bending")
                                                : "compression",
                  applicationVersion(), method);

    // --- Stress and strain ------------------------------------------------------
    const bool isStrain = a.imported.extensionIsStrain;
    const QString word = s.displacementWord();
    if (flexure) {
        QString x = "Stress" + QString(isStrain ? " was" : " and strain were") + " calculated from the force"
                    + (isStrain ? "" : " and the deflection") + " for a specimen "
                    + mm(sp.width.value_or(0)) + " wide and " + mm(sp.thickness.value_or(0))
                    + " thick on a support span of " + mm(s.fixture.span.value_or(0));
        if (p.fixture == "four-point") {
            x += ", loaded at two points " + mm(s.fixture.loadingSpan.value_or(0)) + " apart";
            if (!isStrain && s.fixture.deflectionAt)
                x += *s.fixture.deflectionAt == Fixture::DeflectionAt::Midspan
                         ? ", with the deflection measured at mid-span"
                         : ", with the deflection measured at the loading points";
        }
        t << x + "." + (isStrain ? " Strain is as recorded." : "");
    } else {
        QString x = "Stress is the force over the original cross-section, "
                    + num(crossSection(sp).area.value_or(0) * 1e6) + " mm2; strain is ";
        x += isStrain ? "as recorded"
                      : "the " + word + " over " + (tension ? "the gauge length, " : "the original length, ")
                            + mm(sp.gaugeLength.value_or(0));
        t << x + ".";
    }
    if (!s.compliance().isEmpty() && !tension)
        t << "The machine's compliance was taken out of the " + word + " first.";

    // --- The stiffness, and where strain starts -----------------------------------
    bool line = false;
    for (const ProfileResult &r : p.results) {
        if (r.quantity != "E" && r.quantity != "modulus")
            continue;
        const auto *d = of(r);
        if (!d || !d->fit)
            continue;
        line = true;
        QString x = "The " + named(r) + " was taken from a least-squares line through "
                    + QString::number(d->fit->n) + " samples";
        if (!tension && p.curve.modulus == CurveMethod::Modulus::MaxSlope)
            x += ", the steepest over any " + num(p.curve.maxSlopeWidth * 100) + " % of strain";
        else if (d->window && d->windowAxis == "stress")
            x += " between " + num(d->window->first / 1e6) + " and " + num(d->window->second / 1e6) + " MPa";
        else if (s.modulusWindow)
            x += " between " + num(s.modulusWindow->first * 100) + " and " + num(s.modulusWindow->second * 100)
                 + " % strain as recorded, chosen by the user in place of the procedure's";
        else if (d->window)
            x += " between " + num(d->window->first * 100) + " and " + num(d->window->second * 100) + " % strain";
        // As many digits as it takes to differ from 1, and never rounded to it.
        QString r2 = "1";
        for (int digits = 4; digits <= 9 && r2.toDouble() >= 1; ++digits)
            r2 = QString::number(d->fit->r2, 'f', digits);
        t << x + (r2.toDouble() < 1 ? " (R2 = " + r2 + ")." : QString("."));
    }
    bool strains = false;
    for (const ProfileResult &r : p.results)
        strains = strains || (r.unit == "1" && of(r));
    const bool fromLine = tension ? p.method.strainFromElasticLine : p.curve.zero == CurveMethod::Zero::ElasticLine;
    if (strains)
        t << (fromLine && line ? "Strains are counted from where that line meets zero stress."
                               : "Strains are counted from the recorded zero.");

    // --- The results whose definition a reader needs ---------------------------------
    for (const ProfileResult &r : p.results) {
        if (!of(r))
            continue;
        if (r.primitive == "offset-intersection")
            for (double o : p.method.proofOffsets) {
                if (QString::fromStdString(ms::analysis::proofId(o)) == r.key)
                    t << "The " + named(r) + " is the stress where a line parallel to that one, offset by "
                             + num(o * 100) + " % strain, meets the curve.";
            }
        else if (r.primitive == "sustained-peak")
            t << "The " + named(r) + " is the stress at the peak before the first sustained fall in stress.";
        else if (r.key == "ReL")
            t << "The " + named(r) + " is the lowest stress between that peak and the maximum force"
                     + (p.method.lowerYieldIgnoresTransient ? ", without the first dip after the peak." : ".");
    }
    bool breaks = false, atEnd = false;
    for (const ProfileResult &r : p.results)
        breaks = breaks || (r.primitive == "break" && of(r));
    for (const std::string &f : a.result.flags)
        atEnd = atEnd || f.find("last sample is taken as") != std::string::npos;
    if (breaks)
        t << (atEnd ? "No drop in force marks the break, so the last sample was taken as the break."
                    : "The break is where the force drops at the end of the test.");

    QStringList missing;
    for (const ProfileResult &r : p.results)
        if (!of(r))
            missing << r.id;
    if (!missing.isEmpty())
        t << "Not determined from this test: " + listed(missing) + ".";
    if (!p.designation.isEmpty()
        && a.doc.value("conformity").toObject().value("status").toString() != "to-standard")
        t << "The method of the standard was followed; conformity to it is not claimed.";

    const QString data = "Data file: " + QFileInfo(s.table()->path).fileName() + ", SHA-256 "
                         + QString::fromLatin1(s.table()->sha256) + ". MatterSense procedure: "
                         + p.id + ", version " + p.profileVersion + ", SHA-256 "
                         + QString::fromLatin1(p.sha256) + ".";
    return t.join(" ") + "\n\n" + data + "\n\n" + citation() + "\n";
}

} // namespace ms::core
