#pragma once

#include <QString>

// Pages written for the default browser (Print, Browser Preview). They must
// outlive the call, because the browser reads them later, so old ones are
// removed on the next use and when FastMD exits.
namespace TemporaryPages {

// Writes a new file and returns its path, or an empty string on failure.
QString write(const QString& html);

void removeOld();

}
