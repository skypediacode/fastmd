// Print font size: presets and fallback, the settings key being preloaded, and
// that every emitted rule is print-only, so the page on screen is unchanged.
// Also that the print dialog script does not leave a Plain Text page waiting.

#include "PrintTypography.h"
#include "StartupSettings.h"

#include <QDebug>

namespace {

int failures = 0;

void check(bool condition, const char* message)
{
    if (!condition) {
        ++failures;
        qCritical() << "FAIL:" << message;
    }
}

bool printOnly(const QString& css)
{
    return css.startsWith(QLatin1String("<style>@media print{")) && css.endsWith(QLatin1String("}}</style>"))
        && css.count(QLatin1String("@media")) == 1;
}

} // namespace

int main()
{
    using namespace PrintTypography;

    check(DefaultFontSize == 12, "default is 12px");
    for (const int preset : FontSizePresets)
        check(normalizedFontSize(preset) == preset, "a preset is kept");
    for (const int other : { -1, 0, 9, 17, 400 })
        check(normalizedFontSize(other) == DefaultFontSize, "anything else is the default");
    check(StartupSettings::preloads(QString(FontSizeKey)), "key is preloaded at startup");

    check(markdownPrintCss(13).contains(QLatin1String("#content{zoom:0.8125;}")), "13px of 16px");
    check(markdownPrintCss(16).contains(QLatin1String("#content{zoom:1;}")), "16px is unscaled");
    check(markdownPrintCss(0) == markdownPrintCss(DefaultFontSize), "invalid size in CSS");
    check(markdownPrintCss(13).contains(QLatin1String("white-space:pre-wrap")), "code wraps on paper");
    check(plainTextPrintCss(12).contains(QLatin1String("body>pre{font-size:12px!important;}")), "plain text size");

    check(markdownPrintCss(DefaultFontSize).contains(QLatin1String("#content{zoom:0.75;}")), "12px of 16px");

    const QString script = printDialogScript(QStringLiteral("abc"));
    check(script.startsWith(QLatin1String("<script nonce='abc'>")), "script carries the nonce");
    check(script.contains(QLatin1String("!document.documentElement.hasAttribute('data-fastmd-standalone'))p();")),
          "a page without the preview shell prints at once");
    check(script.contains(QLatin1String("addEventListener('fastmd-preview-rendered'")),
          "a preview page waits for rendering");

    for (const int preset : FontSizePresets) {
        check(printOnly(markdownPrintCss(preset)), "Markdown rules are print-only");
        check(printOnly(plainTextPrintCss(preset)), "Plain Text rules are print-only");
    }

    return failures == 0 ? 0 : 1;
}
