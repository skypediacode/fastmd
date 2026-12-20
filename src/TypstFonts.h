#pragma once

#include <QSet>
#include <QString>
#include <QStringList>

#include <atomic>

// Professional PDF font profiles: coordinated serif/sans/mono/math families
// chosen as one set, resolved against the fonts the selected Typst compiler
// really sees (its embedded fonts, system fonts and FastMD's bundled
// typst\fonts folder). Nothing here runs at startup or when Preferences opens:
// families are listed by `typst fonts` on the export worker, once per
// compiler, and listed again only when a profile looks incomplete.
// No widgets: shared by MainWindow, PreferencesDialog, TypstExport and tests.
namespace TypstFonts {

// Persisted by key(), never by number.
enum class Profile {
    Automatic,
    Academic,
    WindowsNative,
    Modern,
    TypstBuiltIn,
    TemplateDefined,
};

// The concrete profiles in dropdown order, then the Automatic fallback order.
inline constexpr Profile Choices[] = { Profile::Automatic, Profile::Academic, Profile::WindowsNative,
                                       Profile::Modern, Profile::TypstBuiltIn, Profile::TemplateDefined };
inline constexpr Profile AutomaticOrder[] = { Profile::Academic, Profile::WindowsNative,
                                              Profile::TypstBuiltIn };

struct Families {
    QString serif;
    QString sans;
    QString mono;
    QString math;
    bool sansBody = false; // body text and headings set in the sans family
};

// Only for the four concrete profiles. `compatibility` selects Typst
// Built-in's predefined variant for a Typst without New Computer Modern:
// Libertinus Serif for both text roles, the rest unchanged.
Families families(Profile profile, bool compatibility = false);
// Unique primary families a profile (or that variant) needs, in role order.
QStringList requiredFamilies(Profile profile, bool compatibility = false);
// Embedded in every supported Typst: the last entry of each role's list, so
// a .typ compiled where a profile font is missing still has a matching font
// (Libertinus Serif for text: the broadest embedded glyph coverage).
Families embeddedFallback();

QString key(Profile profile);                 // "academic", "windows-native", ...
Profile fromKey(const QString& key);          // unknown or empty -> Automatic
QString displayName(Profile profile);         // "Windows Native"; Automatic adds "(Recommended)"
// Plain-text tooltip for the Preferences dropdown, built from families(),
// AutomaticOrder and embeddedFallback(). Pure text: no font lookup.
QString description(Profile profile);

inline constexpr const char* SettingsKey = "typst/fontProfile";
// QSettings; GUI thread. A missing key is Automatic (also after Restore Defaults).
Profile stored();
void store(Profile profile);

struct Resolution {
    bool ok = false;
    Profile used = Profile::TemplateDefined; // never Automatic
    bool compatibility = false; // Typst Built-in's Libertinus Serif variant
    QStringList missing; // primary families of the requested profile that were not found
    QString note;        // shown after export: an explicit choice that could not be used
    QString error;       // !ok: no complete profile
};
// `available` holds case-folded family names. Automatic takes the first
// complete profile of AutomaticOrder; an explicit profile falls back the same
// way and says so in `note`. TemplateDefined resolves to itself.
Resolution resolve(Profile requested, const QSet<QString>& available);
// True when the first choice for `requested` was not used, so a fresh family
// list (fonts installed since it was cached) could change the outcome.
bool fellBack(Profile requested, const Resolution& resolution);

// FastMD's typst\fonts folder beside the executable, or empty when missing.
QString bundledFontDir();

// Case-folded family names from `typst fonts` output, one per line.
QSet<QString> parseFamilies(const QString& output);

struct Listing {
    bool ok = false;
    bool failedToStart = false; // the compiler itself could not be run
    bool cached = false;
    QSet<QString> families;
    QString error;
};
// `<compiler> fonts [--font-path <fontDir>]`, bounded, on a worker thread.
// Kept per compiler path, modification time and font folder for the session;
// `refresh` lists again.
Listing availableFamilies(const QString& compilerPath, const QString& fontDir, bool refresh = false,
                          const std::atomic_bool* cancel = nullptr);
void clearCache();

}
