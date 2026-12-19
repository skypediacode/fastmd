#include "ExportFormats.h"

#include <QCoreApplication>
#include <QFileInfo>

namespace ExportFormats {

namespace {

QString normalizedExtension(QString extension)
{
    if (extension.startsWith(QLatin1Char('.')))
        extension.remove(0, 1);
    return extension.toLower();
}

QStringList standalone()
{
    return { QStringLiteral("--standalone") };
}

QList<Format> buildRegistry()
{
    const QString s = QStringLiteral("--standalone");
    QList<Format> f;
    // The first six are the dedicated Export As commands; their arguments live
    // here so Other Formats produces byte-for-byte the same files.
    f.append({ QStringLiteral("epub"), QStringLiteral("EPUB"), QStringLiteral("EPUB"),
               QStringLiteral("epub"), { QStringLiteral("epub") },
               { QStringLiteral("--epub-title-page=false") } });
    f.append({ QStringLiteral("plain"), QStringLiteral("TXT"), QStringLiteral("Plain Text"),
               QStringLiteral("plain"), { QStringLiteral("txt"), QStringLiteral("text") }, {} });
    // The "rtf" writer emits a body-only fragment unless --standalone is given.
    f.append({ QStringLiteral("rtf"), QStringLiteral("RTF"), QStringLiteral("Rich Text Format"),
               QStringLiteral("rtf"), { QStringLiteral("rtf") }, standalone() });
    f.append({ QStringLiteral("odt"), QStringLiteral("ODT"), QStringLiteral("OpenDocument Text"),
               QStringLiteral("odt"), { QStringLiteral("odt") }, {} });
    // --standalone adds the compilable preamble; mainfont only takes effect under
    // XeLaTeX/LuaLaTeX and is needed for Vietnamese and other non-ASCII text.
    f.append({ QStringLiteral("latex"), QStringLiteral("LaTeX"), QStringLiteral("LaTeX"),
               QStringLiteral("latex"), { QStringLiteral("tex"), QStringLiteral("latex") },
               { s,
                 QStringLiteral("-V"), QStringLiteral("mainfont=Segoe UI"),
                 QStringLiteral("-V"), QStringLiteral("monofont=Consolas"),
                 QStringLiteral("-V"), QStringLiteral("colorlinks=true"),
                 QStringLiteral("-V"), QStringLiteral("linkcolor=FastMDLink"),
                 QStringLiteral("-V"), QStringLiteral("urlcolor=FastMDLink"),
                 QStringLiteral("-V"), QStringLiteral("toccolor=FastMDLink") },
               QT_TRANSLATE_NOOP("ExportFormats",
                   "Compile with XeLaTeX or LuaLaTeX (not pdfLaTeX) for the FastMD "
                   "sans-serif fonts and correct Unicode/Vietnamese text.") });
    f.append({ QStringLiteral("typst"), QStringLiteral("Typst"), QStringLiteral("Typst"),
               QStringLiteral("typst"), { QStringLiteral("typ"), QStringLiteral("typst") }, standalone(),
               QT_TRANSLATE_NOOP("ExportFormats",
                   "The Typst source is not compiled. Compile it with the Typst compiler "
                   "to produce a PDF.") });

    // Formats offered only through Other Formats.
    f.append({ QStringLiteral("docx"), QStringLiteral("DOCX"), QStringLiteral("Word Document"),
               QStringLiteral("docx"), { QStringLiteral("docx") }, {} });
    f.append({ QStringLiteral("fodt"), QStringLiteral("Flat ODT"), QStringLiteral("Flat OpenDocument Text"),
               QStringLiteral("fodt"), { QStringLiteral("fodt") }, {} });
    f.append({ QStringLiteral("asciidoc"), QStringLiteral("AsciiDoc"), QStringLiteral("AsciiDoc"),
               QStringLiteral("asciidoc"),
               { QStringLiteral("adoc"), QStringLiteral("asciidoc"), QStringLiteral("asc") }, {} });
    f.append({ QStringLiteral("rst"), QStringLiteral("reStructuredText"), QStringLiteral("reStructuredText"),
               QStringLiteral("rst"), { QStringLiteral("rst") }, {} });
    f.append({ QStringLiteral("org"), QStringLiteral("Org Mode"), QStringLiteral("Org Mode"),
               QStringLiteral("org"), { QStringLiteral("org") }, {} });
    f.append({ QStringLiteral("mediawiki"), QStringLiteral("MediaWiki"), QStringLiteral("MediaWiki"),
               QStringLiteral("mediawiki"), { QStringLiteral("mediawiki"), QStringLiteral("wiki") }, {} });
    f.append({ QStringLiteral("textile"), QStringLiteral("Textile"), QStringLiteral("Textile"),
               QStringLiteral("textile"), { QStringLiteral("textile") }, {} });
    f.append({ QStringLiteral("djot"), QStringLiteral("Djot"), QStringLiteral("Djot"),
               QStringLiteral("djot"), { QStringLiteral("dj"), QStringLiteral("djot") }, {} });
    f.append({ QStringLiteral("gfm"), QStringLiteral("Markdown"), QStringLiteral("GitHub Markdown"),
               QStringLiteral("gfm"), { QStringLiteral("md"), QStringLiteral("markdown") }, {} });
    f.append({ QStringLiteral("docbook"), QStringLiteral("DocBook"), QStringLiteral("DocBook XML"),
               QStringLiteral("docbook5"),
               { QStringLiteral("dbk"), QStringLiteral("docbook"), QStringLiteral("xml") }, standalone() });
    f.append({ QStringLiteral("jats"), QStringLiteral("JATS"), QStringLiteral("JATS XML"),
               QStringLiteral("jats"), { QStringLiteral("jats"), QStringLiteral("xml") }, standalone() });
    f.append({ QStringLiteral("opml"), QStringLiteral("OPML"), QStringLiteral("OPML"),
               QStringLiteral("opml"), { QStringLiteral("opml") }, standalone() });
    f.append({ QStringLiteral("texinfo"), QStringLiteral("Texinfo"), QStringLiteral("Texinfo"),
               QStringLiteral("texinfo"),
               { QStringLiteral("texi"), QStringLiteral("texinfo"), QStringLiteral("txi") }, standalone() });
    f.append({ QStringLiteral("context"), QStringLiteral("ConTeXt"), QStringLiteral("ConTeXt"),
               QStringLiteral("context"), { QStringLiteral("ctx"), QStringLiteral("context") }, standalone() });
    f.append({ QStringLiteral("fb2"), QStringLiteral("FictionBook"), QStringLiteral("FictionBook"),
               QStringLiteral("fb2"), { QStringLiteral("fb2") }, {} });
    f.append({ QStringLiteral("icml"), QStringLiteral("ICML"), QStringLiteral("InDesign ICML"),
               QStringLiteral("icml"), { QStringLiteral("icml") }, standalone() });
    f.append({ QStringLiteral("jira"), QStringLiteral("Jira"), QStringLiteral("Jira Wiki Markup"),
               QStringLiteral("jira"), { QStringLiteral("jira") }, {} });
    return f;
}

} // namespace

const QList<Format>& all()
{
    static const QList<Format> registry = buildRegistry();
    return registry;
}

const Format* byId(const QString& id)
{
    for (const Format& f : all())
        if (f.id == id)
            return &f;
    return nullptr;
}

QList<const Format*> forExtension(const QString& extension)
{
    const QString ext = normalizedExtension(extension);
    QList<const Format*> matches;
    if (ext.isEmpty())
        return matches;
    for (const Format& f : all())
        if (f.extensions.contains(ext))
            matches.append(&f);
    return matches;
}

bool isDedicatedElsewhere(const QString& extension)
{
    const QString ext = normalizedExtension(extension);
    return ext == QLatin1String("html") || ext == QLatin1String("htm") || ext == QLatin1String("pdf");
}

namespace {

QString withDefaultExtension(const QString& path, const Format& format)
{
    return path + QLatin1Char('.') + format.extensions.first();
}

} // namespace

Resolution resolve(const QString& path, const Format* selected)
{
    Resolution r;
    r.extension = QFileInfo(path).suffix();
    const QString ext = normalizedExtension(r.extension);

    if (isDedicatedElsewhere(ext)) {
        r.status = Resolution::Status::Dedicated;
        return r;
    }

    if (selected) {
        r.format = selected;
        if (ext.isEmpty() || (forExtension(ext).isEmpty() && !selected->extensions.contains(ext))) {
            // The chosen format decides what is written, so a name without a
            // known extension (including a dotted name such as "Report 1.2")
            // simply gets the format's own extension.
            r.status = Resolution::Status::Ok;
            r.path = withDefaultExtension(path, *selected);
            return r;
        }
        if (selected->extensions.contains(ext)) {
            r.status = Resolution::Status::Ok;
            r.path = path;
            return r;
        }
        r.status = Resolution::Status::Conflict;
        r.candidates = forExtension(ext);
        r.extensionFormat = r.candidates.size() == 1 ? r.candidates.first() : nullptr;
        return r;
    }

    if (ext.isEmpty()) {
        r.status = Resolution::Status::NeedFormat;
        return r;
    }
    r.candidates = forExtension(ext);
    if (r.candidates.isEmpty()) {
        r.status = Resolution::Status::Unsupported;
    } else if (r.candidates.size() > 1) {
        r.status = Resolution::Status::Ambiguous;
    } else {
        r.status = Resolution::Status::Ok;
        r.format = r.candidates.first();
        r.path = path;
    }
    return r;
}

Resolution resolveConflictAsExtension(const Resolution& conflict, const QString& path)
{
    Resolution r = conflict;
    r.status = Resolution::Status::Ok;
    r.format = conflict.extensionFormat;
    r.path = path;
    return r;
}

Resolution resolveConflictAsSelected(const Resolution& conflict, const QString& path)
{
    Resolution r = conflict;
    r.status = Resolution::Status::Ok;
    r.path = withDefaultExtension(path, *conflict.format);
    return r;
}

QString describeFailure(const Resolution& r)
{
    auto tr = [](const char* s) { return QCoreApplication::translate("ExportFormats", s); };
    const QString ext = QLatin1Char('.') + r.extension;
    switch (r.status) {
    case Resolution::Status::NeedFormat:
        return tr("The file name has no extension. Type one (for example .typ or .org) or choose a "
                  "format from the file type list.");
    case Resolution::Status::Unsupported:
        return tr("\"%1\" is not a supported export format. Choose a format from the file type list "
                  "or use a known extension.").arg(ext);
    case Resolution::Status::Ambiguous: {
        QStringList names;
        for (const Format* f : r.candidates)
            names << f->displayName;
        return tr("\"%1\" could be written as %2. Choose the format you want from the file type list.")
            .arg(ext, names.join(QStringLiteral(", ")));
    }
    case Resolution::Status::Dedicated:
        return tr("\"%1\" files are exported with File > Export HTML or File > Export PDF.").arg(ext);
    case Resolution::Status::Conflict:
    case Resolution::Status::Ok:
        break;
    }
    return QString();
}

} // namespace ExportFormats
