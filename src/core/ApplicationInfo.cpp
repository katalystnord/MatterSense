#include "core/ApplicationInfo.h"

namespace ms::core {

QString applicationName()
{
    return QStringLiteral("MatterSense");
}

QString applicationSubtitle()
{
    return QStringLiteral("from testing to material card");
}

QString applicationVersion()
{
    return QStringLiteral(MS_VERSION);
}

QString applicationBuild()
{
    return QStringLiteral(MS_BUILD);
}

} // namespace ms::core
