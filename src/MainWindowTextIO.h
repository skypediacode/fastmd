#pragma once

#include "TextEncoding.h"

#include <QString>
#include <QByteArray>

// Small text-encoding/line-ending helpers shared by MainWindowFile.cpp
// (loading/saving documents) and MainWindowSession.cpp / MainWindowAutoSave.cpp
// (session restore, autosave), so they need external linkage rather than
// staying file-local statics.
//
// detectLineEnding() takes *decoded* text on purpose: a UTF-16 document's
// bytes contain a stray 0x0D for every CRLF, so probing the raw bytes would
// report Classic Mac for an ordinary Windows file.
QString detectLineEnding(const QString& text);
TextEncoding detectEncoding(const QByteArray& data);
QString normalizeLoadedText(QString text);
// Decodes `raw` only if encoding the result again gives the same bytes: Unicode,
// or else the Windows code page. False for binary data; the outputs are then
// left alone. The BOM is not part of the text.
bool decodeExactText(const QByteArray& raw, QString* text, TextEncoding* encoding);
// As above, but shows binary data as well as it can and clears `exact`.
QString decodeAutoText(const QByteArray& raw, TextEncoding* detected = nullptr, bool* exact = nullptr);
// Whether `encoding` has every character of `text`. Ask before saving:
// encodeWithLineEnding() writes UTF-8 rather than lose the ones it lacks.
bool textFitsEncoding(const QString& text, TextEncoding encoding);
QByteArray encodeWithLineEnding(QString text, const QString& lineEnding,
                                TextEncoding encoding = TextEncoding::Utf8);
QString normalizeMarkdownSpacing(const QString& text);
bool readTextFile(const QString& path, QString* content, QString* lineEnding,
                  TextEncoding* encoding = nullptr, bool* exact = nullptr);

enum class EditableTextFileLoadResult {
    Success,
    NotEditable,
    ReadError,
};

EditableTextFileLoadResult loadEditableTextFile(const QString& path, QString* content,
                                                QString* lineEnding,
                                                TextEncoding* encoding = nullptr);
