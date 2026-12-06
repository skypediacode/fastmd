#pragma once

#include <QPalette>
#include <QString>

namespace ApplicationTheme {
// Installs the application palette and stylesheet for "light", "dark" or
// "system", and only when that changes light/dark: Light -> System on a light
// Windows repolishes nothing. While "system" is applied, a change of the
// Windows app mode re-applies it, after Qt has finished handling the change.
bool apply(const QString& theme);
bool isDark();
// Windows' app mode ("Choose your default app mode", AppsUseLightTheme) as Qt's
// platform theme reports it. Not the Windows mode (SystemUsesLightTheme), which
// themes only the taskbar and Start. High contrast has no app mode: the
// contrast theme's window color decides.
bool systemPrefersDark();
bool resolvesDark(const QString& theme);
// The application palette apply() installs for a light or dark theme.
QPalette palette(bool dark);
// The application stylesheet apply() installs for a light or dark theme.
QString styleSheet(bool dark);
// The Editor font family (empty: the built-in Consolas). Set it before the
// first apply() so startup builds the stylesheet once; applyEditorFontFamily()
// changes it later and reinstalls the stylesheet only if the family changed.
void setEditorFontFamily(const QString& family);
QString editorFontFamily();
bool applyEditorFontFamily(const QString& family);
}
