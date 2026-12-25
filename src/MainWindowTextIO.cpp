#include "MainWindowTextIO.h"
#include "SyntaxDefinitionResolver.h"
#include "DocumentModel.h"

#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QStringDecoder>
#include <QStringEncoder>
#include <QStringList>
#include <cstring>
#include <utility>

#include <windows.h>

namespace {

// UTF-8 bytes of `text` with every '\n' written as `lineEnding`. Expanding the
// encoded bytes is cheaper than growing the UTF-16 document first.
QByteArray utf8WithLineEnding(const QString& text, const QByteArray& lineEnding)
{
    const QByteArray utf8 = text.toUtf8();
    const qsizetype breaks = utf8.count('\n');
    QByteArray out(utf8.size() + breaks * (lineEnding.size() - 1), Qt::Uninitialized);
    const char* from = utf8.constData();
    const char* const end = from + utf8.size();
    char* to = out.data();
    while (from < end) {
        const void* found = std::memchr(from, '\n', size_t(end - from));
        const char* stop = found ? static_cast<const char*>(found) : end;
        std::memcpy(to, from, size_t(stop - from));
        to += stop - from;
        if (!found)
            break;
        std::memcpy(to, lineEnding.constData(), size_t(lineEnding.size()));
        to += lineEnding.size();
        from = stop + 1;
    }
    return out;
}

// With "Use Unicode UTF-8" switched on in Windows there is no other system code
// page, but older files are still in the one the user's language used.
UINT ansiCodePage()
{
    static const UINT codePage = [] {
        const UINT system = GetACP();
        if (system != CP_UTF8)
            return system;
        DWORD user = 0;
        GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_IDEFAULTANSICODEPAGE | LOCALE_RETURN_NUMBER,
                        reinterpret_cast<LPWSTR>(&user), sizeof(user) / sizeof(WCHAR));
        return user == 0 || user == CP_UTF8 ? UINT(1252) : UINT(user);
    }();
    return codePage;
}

bool decodeAnsi(const QByteArray& raw, QString* text)
{
    if (raw.isEmpty()) {
        text->clear();
        return true;
    }
    const int size = MultiByteToWideChar(ansiCodePage(), MB_ERR_INVALID_CHARS, raw.constData(),
                                         int(raw.size()), nullptr, 0);
    if (size <= 0)
        return false;
    QString decoded(size, Qt::Uninitialized);
    MultiByteToWideChar(ansiCodePage(), MB_ERR_INVALID_CHARS, raw.constData(), int(raw.size()),
                        reinterpret_cast<wchar_t*>(decoded.data()), size);
    *text = std::move(decoded);
    return true;
}

bool encodeAnsi(const QString& text, QByteArray* bytes)
{
    if (text.isEmpty()) {
        bytes->clear();
        return true;
    }
    const auto* source = reinterpret_cast<const wchar_t*>(text.utf16());
    BOOL replaced = FALSE;
    const int size = WideCharToMultiByte(ansiCodePage(), WC_NO_BEST_FIT_CHARS, source, int(text.size()),
                                         nullptr, 0, nullptr, &replaced);
    if (size <= 0 || replaced)
        return false;
    QByteArray encoded(size, Qt::Uninitialized);
    WideCharToMultiByte(ansiCodePage(), WC_NO_BEST_FIT_CHARS, source, int(text.size()), encoded.data(),
                        size, nullptr, &replaced);
    *bytes = std::move(encoded);
    return !replaced;
}

} // namespace

// ---------------------------------------------------------------------------
QString textEncodingLabel(TextEncoding encoding)
{
    switch (encoding) {
    case TextEncoding::Utf8Bom: return QStringLiteral("UTF-8 with BOM");
    case TextEncoding::Utf16Le: return QStringLiteral("UTF-16 LE");
    case TextEncoding::Utf16Be: return QStringLiteral("UTF-16 BE");
    case TextEncoding::Ansi:
        return ansiCodePage() >= 1250 && ansiCodePage() <= 1258
            ? QStringLiteral("Windows-%1").arg(ansiCodePage())
            : QStringLiteral("Code page %1").arg(ansiCodePage());
    case TextEncoding::Utf8:    break;
    }
    return QStringLiteral("UTF-8");
}

QString detectLineEnding(const QString& text)
{
    // Most documents hold no CR; finding that out is one vectorized scan,
    // where the CRLF search below is not.
    if (!text.contains(QLatin1Char('\r')))
        return text.contains(QLatin1Char('\n')) ? unixLineEnding() : windowsLineEnding();
    if (text.contains(QStringLiteral("\r\n")))
        return windowsLineEnding();
    return classicMacLineEnding();
}

// ---------------------------------------------------------------------------
TextEncoding detectEncoding(const QByteArray& data)
{
    if (data.startsWith("\xEF\xBB\xBF"))
        return TextEncoding::Utf8Bom;
    if (data.size() >= 2) {
        const auto first = static_cast<unsigned char>(data.at(0));
        const auto second = static_cast<unsigned char>(data.at(1));
        // FF FE 00 00 is UTF-32LE, not a UTF-16LE document with two NULs.
        // FastMD does not read UTF-32; leaving it as UTF-8 lets the binary
        // guard in decodeExactText() reject it.
        const bool utf32Le = data.size() >= 4 && data.at(2) == '\0' && data.at(3) == '\0';
        if (first == 0xFF && second == 0xFE && !utf32Le)
            return TextEncoding::Utf16Le;
        if (first == 0xFE && second == 0xFF)
            return TextEncoding::Utf16Be;
    }
    return TextEncoding::Utf8;
}

// ---------------------------------------------------------------------------
QString normalizeLoadedText(QString text)
{
    // One compacting pass: CRLF and lone CR both become LF.
    qsizetype read = text.indexOf(QLatin1Char('\r'));
    if (read < 0)
        return text;
    const qsizetype size = text.size();
    QChar* data = text.data();
    qsizetype write = read;
    while (read < size) {
        data[write++] = QLatin1Char('\n');
        read += read + 1 < size && data[read + 1] == QLatin1Char('\n') ? 2 : 1;
        const qsizetype next = QStringView(data + read, size - read).indexOf(QLatin1Char('\r'));
        const qsizetype run = next < 0 ? size - read : next;
        std::memmove(data + write, data + read, size_t(run) * sizeof(QChar));
        write += run;
        read += run;
    }
    text.truncate(write);
    return text;
}

// ---------------------------------------------------------------------------
bool decodeExactText(const QByteArray& raw, QString* text, TextEncoding* encoding)
{
    TextEncoding detected = detectEncoding(raw);
    const bool utf16 = detected == TextEncoding::Utf16Le || detected == TextEncoding::Utf16Be;
    // Every second byte of ASCII-range UTF-16 is a NUL, so the binary guard
    // only applies to the 8-bit encodings.
    if (!utf16 && raw.contains('\0'))
        return false;

    QStringDecoder decoder(detected == TextEncoding::Utf16Le ? QStringConverter::Utf16LE
                           : detected == TextEncoding::Utf16Be ? QStringConverter::Utf16BE
                           : QStringConverter::Utf8);
    QString decoded = decoder.decode(raw);
    const bool valid = !decoder.hasError()
        && decoder.finalize().error == QStringConverter::FinalizeResultError::NoError;
    if (!valid) {
        QByteArray again;
        if (detected != TextEncoding::Utf8 || !decodeAnsi(raw, &decoded)
            || !encodeAnsi(decoded, &again) || again != raw)
            return false;
        detected = TextEncoding::Ansi;
    } else if (!decoded.isEmpty() && decoded.front() == QChar(0xFEFF)) {
        decoded.removeFirst();
    }
    *text = std::move(decoded);
    if (encoding)
        *encoding = detected;
    return true;
}

// ---------------------------------------------------------------------------
QString decodeAutoText(const QByteArray& raw, TextEncoding* detected, bool* exact)
{
    QString text;
    const bool decoded = decodeExactText(raw, &text, detected);
    if (exact)
        *exact = decoded;
    if (decoded)
        return text;

    const TextEncoding encoding = detectEncoding(raw);
    if (detected)
        *detected = encoding;
    text = encoding == TextEncoding::Utf16Le ? QStringDecoder(QStringDecoder::Utf16LE).decode(raw)
        : encoding == TextEncoding::Utf16Be ? QStringDecoder(QStringDecoder::Utf16BE).decode(raw)
        : QString::fromUtf8(raw);
    if (!text.isEmpty() && text.front() == QChar(0xFEFF))
        text.removeFirst();
    return text;
}

// ---------------------------------------------------------------------------
bool textFitsEncoding(const QString& text, TextEncoding encoding)
{
    QByteArray bytes;
    return encoding != TextEncoding::Ansi || encodeAnsi(text, &bytes);
}

// ---------------------------------------------------------------------------
QByteArray encodeWithLineEnding(QString text, const QString& lineEnding, TextEncoding encoding)
{
    const bool convert = !lineEnding.isEmpty() && lineEnding != unixLineEnding();
    const bool utf16 = encoding == TextEncoding::Utf16Le || encoding == TextEncoding::Utf16Be;
    if (convert && (utf16 || encoding == TextEncoding::Ansi))
        text.replace(QStringLiteral("\n"), lineEnding);
    const auto utf8 = [&] {
        return convert ? utf8WithLineEnding(text, lineEnding.toUtf8()) : text.toUtf8();
    };

    switch (encoding) {
    case TextEncoding::Utf8Bom:
        return QByteArray("\xEF\xBB\xBF", 3) + utf8();
    case TextEncoding::Utf16Le: {
        const QByteArray bytes = QStringEncoder(QStringEncoder::Utf16LE).encode(text);
        return QByteArray("\xFF\xFE", 2) + bytes;
    }
    case TextEncoding::Utf16Be: {
        const QByteArray bytes = QStringEncoder(QStringEncoder::Utf16BE).encode(text);
        return QByteArray("\xFE\xFF", 2) + bytes;
    }
    case TextEncoding::Ansi: {
        QByteArray bytes;
        return encodeAnsi(text, &bytes) ? bytes : text.toUtf8();
    }
    case TextEncoding::Utf8:
        break;
    }
    return utf8();
}

// ---------------------------------------------------------------------------
QString normalizeMarkdownSpacing(const QString& text)
{
    QStringList lines = text.split('\n');
    QStringList out;
    out.reserve(lines.size());

    bool inFence = false;
    QChar fenceChar;
    int blankRun = 0;

    for (const QString& line : lines) {
        int pos = 0;
        while (pos < line.size() && (line.at(pos) == ' ' || line.at(pos) == '\t'))
            ++pos;

        int fenceCount = 0;
        if (pos < line.size() && (line.at(pos) == '`' || line.at(pos) == '~')) {
            fenceChar = line.at(pos);
            while (pos + fenceCount < line.size() && line.at(pos + fenceCount) == fenceChar)
                ++fenceCount;
        }

        if (fenceCount >= 3) {
            if (!inFence) {
                inFence = true;
            } else if (line.at(pos) == fenceChar) {
                inFence = false;
            }
            blankRun = 0;
            out.append(line);
            continue;
        }

        if (inFence) {
            out.append(line);
            continue;
        }

        if (line.trimmed().isEmpty()) {
            ++blankRun;
            if (blankRun == 1)
                out.append(QString());
            continue;
        }

        blankRun = 0;
        out.append(line);
    }

    return out.join('\n');
}

// ---------------------------------------------------------------------------
bool readTextFile(const QString& path, QString* content, QString* lineEnding,
                  TextEncoding* encoding, bool* exact)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;

    const QByteArray raw = f.readAll();
    TextEncoding detected = TextEncoding::Utf8;
    const QString text = decodeAutoText(raw, &detected, exact);
    if (encoding)
        *encoding = detected;
    if (lineEnding)
        *lineEnding = detectLineEnding(text);
    if (content)
        *content = normalizeLoadedText(text);
    return true;
}

// ---------------------------------------------------------------------------
EditableTextFileLoadResult loadEditableTextFile(const QString& path, QString* content,
                                                QString* lineEnding, TextEncoding* encoding)
{
    const QFileInfo info(path);
    if (!info.isFile())
        return EditableTextFileLoadResult::ReadError;

    const auto definition = SyntaxDefinitionResolver::resolve(path, EditorMode::PlainText);
    static QMimeDatabase mimeDatabase;
    const auto mimeType = mimeDatabase.mimeTypeForFile(info, QMimeDatabase::MatchExtension);
    const bool isTextMimeType = mimeType.name().startsWith(QStringLiteral("text/"))
        || mimeType.inherits(QStringLiteral("text/plain"));
    if (!definition.isValid() && !isTextMimeType)
        return EditableTextFileLoadResult::NotEditable;

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return EditableTextFileLoadResult::ReadError;

    const QByteArray raw = f.readAll();
    if (f.error() != QFile::NoError)
        return EditableTextFileLoadResult::ReadError;

    QString text;
    if (!decodeExactText(raw, &text, encoding))
        return EditableTextFileLoadResult::NotEditable;
    if (lineEnding)
        *lineEnding = detectLineEnding(text);
    if (content)
        *content = normalizeLoadedText(std::move(text));
    return EditableTextFileLoadResult::Success;
}
