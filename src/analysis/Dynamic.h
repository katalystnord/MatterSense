#pragma once

// Dynamic mechanical (thermal) analysis: storage and loss modulus against
// temperature at one frequency, and the glass transition read from them.
// Temperatures in C throughout, moduli in Pa.
//
// The transition is given by the four readings of ISO 6721-11 (2012,
// clause 3): the inflection of the storage modulus, the peak of the loss
// modulus, the peak of tan delta, and the onset where two tangents to the
// storage modulus meet.

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ms::analysis {

struct DynamicPoint {
    double temperature = 0;
    double storage = 0;
    double loss = 0;
};

// The points of one frequency, by rising temperature. A run that heats and
// cools is not one curve: the longest stretch in one direction is kept.
struct DynamicCurve {
    std::vector<DynamicPoint> points;
    double spacing = 0;      // the median step in temperature
    bool turned = false;     // the rest of the run was left out
    int molten = 0;          // points left out at the hot end: under 1/10000 of the stiffest
};
DynamicCurve dynamicCurve(const std::vector<DynamicPoint> &asRecorded);

struct DynamicValue {
    double storage = 0, loss = 0;
    double tanDelta() const { return loss / storage; }
};
// Smoothed over about 4 C (more where points are sparse); none outside the
// measured temperatures.
std::optional<DynamicValue> dynamicAt(const DynamicCurve &c, double temperature);

struct Reading {
    std::optional<double> temperature;
    std::string why;         // when there is none
};
struct Tangent {
    double slope = 0, at = 0, storage = 0;  // the line through (at, storage)
};
struct GlassTransition {
    Reading inflection, lossPeak, tanDeltaPeak, onset;
    double tanDeltaHeight = 0;
    std::optional<std::pair<Tangent, Tangent>> tangents;  // before, and in, the fall
};
// between: where to look, when a sample has more than one transition or
// melts; the whole curve when not given.
using TemperatureRange = std::optional<std::pair<double, double>>;
GlassTransition glassTransition(const DynamicCurve &c, const TemperatureRange &between = {});

} // namespace ms::analysis
