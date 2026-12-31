#include "analysis/Dynamic.h"

#include <Eigen/Dense>

#include <algorithm>
#include <cmath>

namespace ms::analysis {

namespace {

constexpr double kHalfWindow = 4.0;  // C
constexpr double kStep = 0.1;        // C, between the temperatures looked at
constexpr double kTurn = 5.0;        // C back before a run counts as turned

struct Local {
    double value = 0, slope = 0;
};

// A quadratic fitted around t, near points counting most (tricube weights).
template <class F>
Local localFit(const std::vector<DynamicPoint> &p, double t, double half, F of)
{
    auto lo = std::lower_bound(p.begin(), p.end(), t - half,
                               [](const DynamicPoint &a, double v) { return a.temperature < v; });
    auto hi = std::upper_bound(p.begin(), p.end(), t + half,
                               [](double v, const DynamicPoint &a) { return v < a.temperature; });
    while (hi - lo < 4 && (lo != p.begin() || hi != p.end())) {
        if (lo != p.begin())
            --lo;
        if (hi != p.end())
            ++hi;
    }
    double reach = half;
    for (auto i = lo; i != hi; ++i)
        reach = std::max(reach, std::abs(i->temperature - t) * 1.001);
    Eigen::Matrix3d a = Eigen::Matrix3d::Zero();
    Eigen::Vector3d b = Eigen::Vector3d::Zero();
    for (auto i = lo; i != hi; ++i) {
        const double u = (i->temperature - t) / reach;
        const double k = 1 - std::pow(std::abs(u), 3), w = k * k * k;
        const Eigen::Vector3d x(1, u, u * u);
        a += w * x * x.transpose();
        b += w * of(*i) * x;
    }
    const Eigen::Vector3d s = a.completeOrthogonalDecomposition().solve(b);
    return {s[0], s[1] / reach};
}

double half(const DynamicCurve &c) { return std::max(kHalfWindow, 2.5 * c.spacing); }

Local storageAt(const DynamicCurve &c, double t)
{
    // On the logarithm: the modulus falls by decades.
    const Local l = localFit(c.points, t, half(c), [](const DynamicPoint &p) { return std::log(p.storage); });
    const double e = std::exp(l.value);
    return {e, e * l.slope};
}

struct Sampled {
    std::vector<double> t, storage, slope, loss, tan;
};

// The highest local maximum that stands clear of the curve on both sides.
int peak(const std::vector<double> &y, int from, int to)
{
    int best = -1;
    for (int i = from + 1; i < to; ++i) {
        if (y[i] <= y[i - 1] || y[i] < y[i + 1] || (best >= 0 && y[i] <= y[best]))
            continue;
        const double left = *std::min_element(y.begin() + from, y.begin() + i);
        const double right = *std::min_element(y.begin() + i, y.begin() + to + 1);
        if (std::max(left, right) < 0.9 * y[i])
            best = i;
    }
    return best;
}

} // namespace

DynamicCurve dynamicCurve(const std::vector<DynamicPoint> &r)
{
    DynamicCurve c;
    if (r.empty())
        return c;
    // Cut where the temperature turns back by more than kTurn.
    std::vector<int> cuts{0};
    int extreme = 0, direction = 0;
    for (int i = 1; i < int(r.size()); ++i) {
        const double fromExtreme = r[i].temperature - r[extreme].temperature;
        if (direction == 0) {
            if (std::abs(fromExtreme) > kTurn) {
                direction = fromExtreme > 0 ? 1 : -1;
                extreme = i;
            }
        } else if (fromExtreme * direction > 0) {
            extreme = i;
        } else if (-fromExtreme * direction > kTurn) {
            cuts.push_back(extreme);
            direction = -direction;
            extreme = i;
        }
    }
    cuts.push_back(int(r.size()) - 1);
    int best = 0;
    const auto span = [&](int k) { return std::abs(r[cuts[k + 1]].temperature - r[cuts[k]].temperature); };
    for (int k = 1; k + 1 < int(cuts.size()); ++k)
        if (span(k) > span(best))
            best = k;
    c.turned = cuts.size() > 2;
    c.points.assign(r.begin() + cuts[best], r.begin() + cuts[best + 1] + 1);
    std::stable_sort(c.points.begin(), c.points.end(),
                     [](const DynamicPoint &a, const DynamicPoint &b) { return a.temperature < b.temperature; });
    // A sample that has melted or broken carries nothing: what is left is noise.
    double stiffest = 0;
    for (const DynamicPoint &p : c.points)
        stiffest = std::max(stiffest, p.storage);
    const auto gone = std::find_if(c.points.begin(), c.points.end(),
                                   [&](const DynamicPoint &p) { return p.storage < 1e-4 * stiffest; });
    c.molten = int(c.points.end() - gone);
    c.points.erase(gone, c.points.end());
    std::vector<double> d;
    for (std::size_t i = 1; i < c.points.size(); ++i)
        d.push_back(c.points[i].temperature - c.points[i - 1].temperature);
    if (!d.empty()) {
        std::nth_element(d.begin(), d.begin() + d.size() / 2, d.end());
        c.spacing = d[d.size() / 2];
    }
    return c;
}

std::optional<DynamicValue> dynamicAt(const DynamicCurve &c, double t)
{
    const auto &p = c.points;
    if (p.empty() || t < p.front().temperature - 0.05 || t > p.back().temperature + 0.05)
        return std::nullopt;
    if (p.size() == 1)
        return DynamicValue{p[0].storage, p[0].loss};
    if (p.size() < 5 || c.spacing > 2) {
        // Sparse: between the two neighbors, nothing invented.
        auto hi = std::lower_bound(p.begin(), p.end(), t,
                                   [](const DynamicPoint &a, double v) { return a.temperature < v; });
        hi = std::clamp(hi, p.begin() + 1, p.end() - 1);
        const auto lo = hi - 1;
        const double w = hi->temperature - lo->temperature;
        const double u = w > 0 ? std::clamp((t - lo->temperature) / w, 0.0, 1.0) : 0.5;
        return DynamicValue{std::exp((1 - u) * std::log(lo->storage) + u * std::log(hi->storage)),
                            (1 - u) * lo->loss + u * hi->loss};
    }
    return DynamicValue{storageAt(c, t).value,
                        localFit(p, t, half(c), [](const DynamicPoint &q) { return q.loss; }).value};
}

GlassTransition glassTransition(const DynamicCurve &whole, const TemperatureRange &between)
{
    GlassTransition g;
    DynamicCurve c = whole;
    if (between)
        std::erase_if(c.points, [&](const DynamicPoint &q) {
            return q.temperature < between->first || q.temperature > between->second;
        });
    const auto &p = c.points;
    if (p.size() < 8 || p.back().temperature - p.front().temperature < 15) {
        const std::string why = "needs a temperature sweep: this has "
                                + std::to_string(p.size()) + " temperature(s) at the chosen frequency";
        g.inflection.why = g.lossPeak.why = g.tanDeltaPeak.why = g.onset.why = why;
        return g;
    }
    Sampled s;
    const double first = p.front().temperature;
    const int n = int((p.back().temperature - first) / kStep) + 1;
    for (int i = 0; i < n; ++i) {
        const double t = first + i * kStep;
        const Local e = storageAt(c, t);
        s.t.push_back(t);
        s.storage.push_back(e.value);
        s.slope.push_back(e.slope);
        s.loss.push_back(localFit(p, t, half(c), [](const DynamicPoint &q) { return q.loss; }).value);
        s.tan.push_back(localFit(p, t, half(c), [](const DynamicPoint &q) { return q.loss / q.storage; }).value);
    }
    const auto index = [&](double t) { return std::clamp(int(std::lround((t - first) / kStep)), 0, n - 1); };

    int from = 0, to = n - 1;
    if (const int i = peak(s.tan, 0, n - 1); i >= 0) {
        g.tanDeltaPeak.temperature = s.t[i];
        g.tanDeltaHeight = s.tan[i];
        // The same transition, not a smaller one far below it.
        from = index(s.t[i] - 50);
        to = i;
    } else {
        g.tanDeltaPeak.why = "tan delta has no peak within the measured temperatures";
    }
    if (const int i = peak(s.loss, from, to); i >= 0)
        g.lossPeak.temperature = s.t[i];
    else
        g.lossPeak.why = "the loss modulus has no peak within the measured temperatures";

    if (!g.tanDeltaPeak.temperature && !g.lossPeak.temperature) {
        g.inflection.why = g.onset.why = "no transition found within the measured temperatures";
        return g;
    }
    if (!g.tanDeltaPeak.temperature) {
        from = index(*g.lossPeak.temperature - 30);
        to = index(*g.lossPeak.temperature + 30);
    }
    int steepest = from;
    for (int i = from; i <= to; ++i)
        if (s.slope[i] < s.slope[steepest])
            steepest = i;
    if (steepest == from || steepest == to || s.slope[steepest] >= 0) {
        g.inflection.why = g.onset.why = "the storage modulus has no inflection within the measured temperatures";
        return g;
    }
    g.inflection.temperature = s.t[steepest];

    // The curve before the fall, over 15 C: up to where its slope has left
    // the gentlest of the 60 C before by a twentieth of the way to the
    // steepest. A glassy modulus slopes too, so none is not the measure.
    double gentle = s.slope[steepest];
    for (int i = std::max(0, steepest - int(60 / kStep)); i < steepest; ++i)
        gentle = std::max(gentle, s.slope[i]);
    int calm = steepest;
    while (calm >= 0 && s.slope[calm] < gentle + 0.05 * (s.slope[steepest] - gentle))
        --calm;
    const int begin = calm - int(15 / kStep);
    if (begin < 0) {
        g.onset.why = "the measurement starts too close to the transition";
        return g;
    }
    double mt = 0, me = 0, tt = 0, te = 0;
    const int count = calm - begin + 1;
    for (int i = begin; i <= calm; ++i) {
        mt += s.t[i] / count;
        me += s.storage[i] / count;
    }
    for (int i = begin; i <= calm; ++i) {
        tt += (s.t[i] - mt) * (s.t[i] - mt);
        te += (s.t[i] - mt) * (s.storage[i] - me);
    }
    const Tangent before{te / tt, mt, me}, fall{s.slope[steepest], s.t[steepest], s.storage[steepest]};
    g.onset.temperature = (fall.storage - fall.slope * fall.at - before.storage + before.slope * before.at)
                          / (before.slope - fall.slope);
    g.tangents = {before, fall};
    return g;
}

} // namespace ms::analysis
