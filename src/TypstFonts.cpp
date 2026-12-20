#include "TypstFonts.h"

#include "ConverterProcess.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QObject>
#include <QProcess>
#include <QSettings>

namespace {

struct CacheEntry {
    QDateTime modified;
    QSet<QString> families;
};

QMutex& cacheMutex()
{
    static QMutex mutex;
    return mutex;
}

QHash<QString, CacheEntry>& cache()
{
    static QHash<QString, CacheEntry> entries;
    return entries;
}

QStringList listMissing(const QStringList& required, const QSet<QString>& available)
{
    QStringList missing;
    for (const QString& family : required) {
        if (!available.contains(family.toCaseFolded()))
            missing << family;
    }
    return missing;
}

} // namespace

namespace TypstFonts {

Families families(Profile profile, bool compatibility)
{
    switch (profile) {
    case Profile::Academic:
        return { QStringLiteral("STIX Two Text"), QStringLiteral("SourceSans3VF"),
                 QStringLiteral("DejaVu Sans Mono"), QStringLiteral("STIX Two Math"), false };
    case Profile::WindowsNative:
        return { QStringLiteral("Cambria"), QStringLiteral("Calibri"),
                 QStringLiteral("Consolas"), QStringLiteral("Cambria Math"), false };
    case Profile::Modern:
        return { QStringLiteral("Cambria"), QStringLiteral("Segoe UI"),
                 QStringLiteral("Consolas"), QStringLiteral("Cambria Math"), true };
    case Profile::TypstBuiltIn:
        // LaTeX-style text matching its math font. Typst embeds no sans-serif
        // text family, so the sans role uses it too.
        if (compatibility)
            return embeddedFallback();
        return { QStringLiteral("New Computer Modern"), QStringLiteral("New Computer Modern"),
                 QStringLiteral("DejaVu Sans Mono"), QStringLiteral("New Computer Modern Math"), false };
    case Profile::Automatic:
    case Profile::TemplateDefined:
        break;
    }
    return {};
}

Families embeddedFallback()
{
    return { QStringLiteral("Libertinus Serif"), QStringLiteral("Libertinus Serif"),
             QStringLiteral("DejaVu Sans Mono"), QStringLiteral("New Computer Modern Math"), false };
}

QStringList requiredFamilies(Profile profile, bool compatibility)
{
    const Families f = families(profile, compatibility);
    QStringList out;
    for (const QString& family : { f.serif, f.sans, f.mono, f.math }) {
        if (!family.isEmpty() && !out.contains(family))
            out << family;
    }
    return out;
}

QString key(Profile profile)
{
    switch (profile) {
    case Profile::Automatic:       return QStringLiteral("automatic");
    case Profile::Academic:        return QStringLiteral("academic");
    case Profile::WindowsNative:   return QStringLiteral("windows-native");
    case Profile::Modern:          return QStringLiteral("modern");
    case Profile::TypstBuiltIn:    return QStringLiteral("typst-built-in");
    case Profile::TemplateDefined: return QStringLiteral("template-defined");
    }
    return QStringLiteral("automatic");
}

Profile fromKey(const QString& text)
{
    for (const Profile profile : Choices) {
        if (key(profile) == text)
            return profile;
    }
    return Profile::Automatic;
}

QString displayName(Profile profile)
{
    switch (profile) {
    case Profile::Automatic:       return QObject::tr("Automatic (Recommended)");
    case Profile::Academic:        return QObject::tr("Academic");
    case Profile::WindowsNative:   return QObject::tr("Windows Native");
    case Profile::Modern:          return QObject::tr("Modern");
    case Profile::TypstBuiltIn:    return QObject::tr("Typst Built-in");
    case Profile::TemplateDefined: return QObject::tr("Template-defined");
    }
    return {};
}

QString description(Profile profile)
{
    QStringList lines;
    switch (profile) {
    case Profile::Automatic: {
        QStringList order;
        for (const Profile choice : AutomaticOrder)
            order << displayName(choice);
        return QObject::tr("Automatically selects the first available profile:") + u'\n'
            + order.join(QStringLiteral(" \u2192 ")) + QStringLiteral("\n\n")
            + QObject::tr("%1 is available through manual selection only.").arg(displayName(Profile::Modern));
    }
    case Profile::TemplateDefined:
        return QObject::tr("Uses the typography defined by the Typst template.") + QStringLiteral("\n\n")
            + QObject::tr("Application-managed font profiles are bypassed.");
    case Profile::Academic:
        lines << QObject::tr("Professional scientific and academic typography.");
        break;
    case Profile::WindowsNative:
        lines << QObject::tr("Familiar Windows document typography.");
        break;
    case Profile::Modern:
        lines << QObject::tr("Contemporary sans-serif typography.");
        break;
    case Profile::TypstBuiltIn:
        lines << QObject::tr("LaTeX-style typography using Typst's embedded fonts.");
        break;
    }
    lines << QString();
    const Families f = families(profile);
    if (f.serif == f.sans)
        lines << QObject::tr("Text: %1").arg(f.serif);
    else
        lines << QObject::tr("Serif: %1").arg(f.serif) << QObject::tr("Sans-serif: %1").arg(f.sans);
    lines << QObject::tr("Monospace: %1").arg(f.mono) << QObject::tr("Math: %1").arg(f.math);
    if (profile == Profile::TypstBuiltIn) {
        lines << QString()
              << QObject::tr("Uses %1 for text when %2\nis unavailable in older Typst versions.")
                     .arg(families(profile, true).serif, f.serif);
    }
    return lines.join(u'\n');
}

Profile stored()
{
    return fromKey(QSettings().value(QLatin1StringView(SettingsKey)).toString());
}

void store(Profile profile)
{
    QSettings settings;
    if (profile == Profile::Automatic)
        settings.remove(QLatin1StringView(SettingsKey));
    else
        settings.setValue(QLatin1StringView(SettingsKey), key(profile));
}

Resolution resolve(Profile requested, const QSet<QString>& available)
{
    Resolution r;
    if (requested == Profile::TemplateDefined) {
        r.ok = true;
        r.used = Profile::TemplateDefined;
        return r;
    }
    // Typst Built-in is complete through its predefined variant too.
    const auto compatible = [&available](Profile profile) {
        return profile == Profile::TypstBuiltIn
            && listMissing(requiredFamilies(profile, true), available).isEmpty();
    };
    const bool explicitChoice = requested != Profile::Automatic;
    if (explicitChoice) {
        r.missing = listMissing(requiredFamilies(requested), available);
        if (r.missing.isEmpty() || compatible(requested)) {
            r.ok = true;
            r.used = requested;
            r.compatibility = !r.missing.isEmpty();
            if (r.compatibility) {
                r.note = QObject::tr("This Typst has no %1, so the Typst Built-in font profile used "
                                     "Libertinus Serif for text.")
                             .arg(r.missing.join(QStringLiteral(", ")));
            }
            return r;
        }
    }
    QStringList allMissing;
    for (const Profile candidate : AutomaticOrder) {
        if (candidate == requested)
            continue;
        const QStringList missing = listMissing(requiredFamilies(candidate), available);
        if (missing.isEmpty() || compatible(candidate)) {
            r.ok = true;
            r.used = candidate;
            r.compatibility = !missing.isEmpty();
            if (explicitChoice) {
                r.note = QObject::tr("The %1 font profile is not available to Typst (missing: %2). "
                                     "%3 was used instead; your Font profile setting is unchanged.")
                             .arg(displayName(requested), r.missing.join(QStringLiteral(", ")),
                                  displayName(candidate));
            }
            return r;
        }
        for (const QString& family : candidate == Profile::TypstBuiltIn
                                         ? listMissing(requiredFamilies(candidate, true), available)
                                         : missing) {
            if (!allMissing.contains(family))
                allMissing << family;
        }
    }
    for (const QString& family : std::as_const(r.missing)) {
        if (!allMissing.contains(family))
            allMissing.prepend(family);
    }
    r.error = QObject::tr("No complete font profile is available to Typst. Missing fonts: %1.\n\n"
                          "Typst normally embeds New Computer Modern, New Computer Modern Math, Libertinus Serif "
                          "and DejaVu Sans Mono; "
                          "this Typst may be a build without them, or TYPST_IGNORE_EMBEDDED_FONTS is set. "
                          "Use an official Typst release, or choose Template-defined in "
                          "Preferences > Files > Font profile to let the template pick its fonts.")
                  .arg(allMissing.join(QStringLiteral(", ")));
    return r;
}

bool fellBack(Profile requested, const Resolution& resolution)
{
    if (!resolution.ok || resolution.compatibility)
        return true;
    if (requested == Profile::TemplateDefined)
        return false;
    const Profile first = requested == Profile::Automatic ? AutomaticOrder[0] : requested;
    return resolution.used != first;
}

QString bundledFontDir()
{
    const QString dir = QCoreApplication::applicationDirPath() + QStringLiteral("/typst/fonts");
    return QFileInfo(dir).isDir() ? dir : QString();
}

QSet<QString> parseFamilies(const QString& output)
{
    QSet<QString> out;
    for (const QStringView line : QStringView(output).split(u'\n')) {
        const QStringView family = line.trimmed();
        if (!family.isEmpty())
            out.insert(family.toString().toCaseFolded());
    }
    return out;
}

Listing availableFamilies(const QString& compilerPath, const QString& fontDir, bool refresh,
                          const std::atomic_bool* cancel)
{
    Listing listing;
    const QFileInfo compiler(compilerPath);
    const QString cacheKey = QDir::cleanPath(compiler.absoluteFilePath()).toCaseFolded()
                           + QLatin1Char('|') + fontDir.toCaseFolded();
    const QDateTime modified = compiler.lastModified();
    if (!refresh) {
        const QMutexLocker lock(&cacheMutex());
        const auto it = cache().constFind(cacheKey);
        if (it != cache().constEnd() && it->modified == modified) {
            listing.ok = true;
            listing.cached = true;
            listing.families = it->families;
            return listing;
        }
    }

#ifdef Q_OS_WIN
    ConverterProcess::Job job;
#endif
    QProcess process;
#ifdef Q_OS_WIN
    job.configure(process);
#endif
    QStringList args { QStringLiteral("fonts") };
    if (!fontDir.isEmpty())
        args << QStringLiteral("--font-path") << QDir::toNativeSeparators(fontDir);
    process.start(compilerPath, args);
    const bool finished = ConverterProcess::waitForProcessBounded(process, 10000, 30000, cancel);
#ifdef Q_OS_WIN
    if (!finished)
        job.stop();
#endif
    if (process.error() == QProcess::FailedToStart) {
        listing.failedToStart = true;
        listing.error = QObject::tr("Typst could not be started:\n%1").arg(QDir::toNativeSeparators(compilerPath));
        return listing;
    }
    const QString output = QString::fromUtf8(process.readAllStandardOutput());
    if (!finished || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        QString detail = QString::fromUtf8(process.readAllStandardError()).trimmed();
        if (detail.size() > 1000)
            detail = detail.left(1000) + QStringLiteral("\n…");
        listing.error = QObject::tr("FastMD could not list the fonts available to Typst (typst fonts).")
                      + (detail.isEmpty() ? QString() : QStringLiteral("\n\n") + detail);
        return listing;
    }
    listing.ok = true;
    listing.families = parseFamilies(output);
    const QMutexLocker lock(&cacheMutex());
    cache().insert(cacheKey, { modified, listing.families });
    return listing;
}

void clearCache()
{
    const QMutexLocker lock(&cacheMutex());
    cache().clear();
}

}
