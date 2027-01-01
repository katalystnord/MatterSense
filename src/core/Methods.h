#pragma once

// A methods text for a paper: how this test was analyzed, in sentences to
// paste. Everything in it comes from the analysis as it was run; what was
// not determined is named, and conformity to the standard is not claimed
// where the results do not have it (tenet 9).

#include <QString>

namespace ms::core {

class Session;

// Plain text, paragraphs separated by an empty line; empty while there is
// no analysis.
QString methodsText(const Session &session);

// The reference to MatterSense itself, as README and CITATION.cff give it.
QString citation();

} // namespace ms::core
