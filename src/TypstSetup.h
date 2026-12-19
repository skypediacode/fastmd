#pragma once

#include "TypstCompiler.h"

class QWidget;

// First-use setup for Professional PDF: explains that Typst is needed and
// offers Install Typst (WinGet in a visible console), Copy Command, Locate
// Typst... and Cancel. Returns the validated compiler, or an invalid Info.
namespace TypstSetup {

TypstCompiler::Info run(QWidget* parent);

// File dialog for typst.exe, then validation. Invalid with `error` set when the
// chosen file is not a supported Typst; invalid with no error when canceled.
TypstCompiler::Info locate(QWidget* parent, QString* error);

}
