#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// What a set of dragged files and folders can do on the Start Page.
namespace FileDrop {

enum class Action { Open, OpenFolder, Import };

struct Zone {
    Action action = Action::Open;
    QStringList paths;
    // Dragged items this action leaves alone; shown before and after the drop.
    QStringList excluded;
};

struct Plan {
    // Empty when nothing dragged can be handled; rejected then says why.
    QList<Zone> zones;
    QStringList rejected;
    bool tooManyFolders = false;
};

// Classifies by name and file system type only; no file is opened or read.
Plan plan(const QStringList& paths);

}
