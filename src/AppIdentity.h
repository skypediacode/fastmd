#pragma once

#include <QStandardPaths>
#include <QString>

// The same FastMD.exe runs unpackaged (portable ZIP, dev build) and inside the
// Store MSIX. Both are full-trust processes in the same session, so anything
// named in the session namespace or written to the real AppData folders is
// shared unless it carries the deployment in its name. The package identity is
// read once per process.
namespace AppIdentity {

bool isPackaged();

// Base name of the single-instance mutex and local server.
QString instanceKey();

// QStandardPaths::writableLocation(), except that a packaged process gets its
// package's private LocalCache for AppDataLocation and AppLocalDataLocation.
// MSIX only redirects AppData writes into that folder when the real folder did
// not exist yet, so on a machine that ran the portable build first the two
// deployments would otherwise share recovery snapshots and WebView2 profiles.
QString writableLocation(QStandardPaths::StandardLocation location);

}
