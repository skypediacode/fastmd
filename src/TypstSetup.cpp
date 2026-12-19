#include "TypstSetup.h"

#include "ConverterProcess.h"
#include "ThemedMessageBox.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QPushButton>

#include <functional>

namespace {

TypstCompiler::Info withWaitCursor(const std::function<TypstCompiler::Info()>& work)
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    TypstCompiler::Info info = work();
    QApplication::restoreOverrideCursor();
    return info;
}

// Runs `winget install typst` in its own console window, where WinGet can show
// its agreements and progress. No elevation and no --accept flags: the user
// answers WinGet directly. Cancel ends WinGet and everything it started.
TypstCompiler::Info installWithWinget(QWidget* parent, QString* note)
{
    const QString winget = TypstCompiler::wingetExecutable();
    if (winget.isEmpty()) {
        *note = QObject::tr("WinGet is not available on this computer. Install App Installer from the "
                            "Microsoft Store, or install Typst another way and use Locate Typst.");
        return {};
    }

#ifdef Q_OS_WIN
    ConverterProcess::Job job;
#endif
    QProcess process;
#ifdef Q_OS_WIN
    if (!job.configure(process, true)) {
        process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
            args->flags |= CREATE_NEW_CONSOLE;
            args->startupInfo->dwFlags &= ~STARTF_USESTDHANDLES;
        });
    }
#endif

    ThemedMessageBox box(parent);
    box.setIcon(QMessageBox::Information);
    box.setWindowTitle(QObject::tr("Install Typst"));
    box.setText(QObject::tr("Installing Typst with WinGet…"));
    box.setInformativeText(QObject::tr("WinGet is running in a separate console window. Answer any "
                                       "questions there. This message closes when WinGet finishes."));
    box.polishContentLayout();
    box.setStandardButtons(QMessageBox::Cancel);

    bool finished = false;
    QObject::connect(&process, &QProcess::finished, &box, [&finished, &box]() {
        finished = true;
        box.done(0);
    });
    QObject::connect(&process, &QProcess::errorOccurred, &box, [&finished, &box](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            finished = true;
            box.done(0);
        }
    });
    process.start(winget, { QStringLiteral("install"), QStringLiteral("typst") });
    if (!finished)
        box.exec();

    if (!finished) {
#ifdef Q_OS_WIN
        job.stop();
#endif
        process.kill();
        process.waitForFinished(2000);
        *note = QObject::tr("The installation was canceled.");
        return {};
    }
    if (process.error() == QProcess::FailedToStart) {
        *note = QObject::tr("WinGet could not be started.");
        return {};
    }
    const int exitCode = process.exitCode();
    const TypstCompiler::Info info = withWaitCursor([] { return TypstCompiler::discover(); });
    if (!info.isValid()) {
        *note = QObject::tr("WinGet finished (exit code %1), but Typst %2 or later was not found. "
                            "Check the WinGet window for details, or use Locate Typst.")
                    .arg(exitCode)
                    .arg(TypstCompiler::minimumVersion());
    }
    return info;
}

} // namespace

namespace TypstSetup {

TypstCompiler::Info locate(QWidget* parent, QString* error)
{
    const QString current = TypstCompiler::cached().path;
    const QString startDir = current.isEmpty() ? QDir::homePath() : QFileInfo(current).absolutePath();
    const QString path = QFileDialog::getOpenFileName(
        parent, QObject::tr("Locate Typst"), startDir,
        QObject::tr("Typst compiler (typst.exe);;Programs (*.exe)"));
    if (path.isEmpty())
        return {};
    QString probeError;
    const TypstCompiler::Info info = withWaitCursor([&path, &probeError]() -> TypstCompiler::Info {
        const QString version = TypstCompiler::probe(path, &probeError);
        return version.isEmpty() ? TypstCompiler::Info{} : TypstCompiler::Info{ path, version };
    });
    if (!info.isValid() && error)
        *error = QObject::tr("%1 cannot be used. %2").arg(QDir::toNativeSeparators(path), probeError);
    return info;
}

TypstCompiler::Info run(QWidget* parent)
{
    QString note;
    for (;;) {
        ThemedMessageBox box(parent);
        box.setIcon(QMessageBox::Information);
        box.setWindowTitle(QObject::tr("Professional PDF (Typst)"));
        box.setText(QObject::tr("Professional PDF export requires Typst"));
        QString info = QObject::tr(
            "Typst %1 or later is a free and open-source typesetting system, installed separately.\n\n"
            "Install Typst using Windows Package Manager:\n%2\n\n"
            "If Typst is already installed, choose Locate Typst.")
            .arg(TypstCompiler::minimumVersion(), QString::fromLatin1(TypstCompiler::WingetCommand));
        const bool hasWinget = !TypstCompiler::wingetExecutable().isEmpty();
        if (!hasWinget)
            info += QStringLiteral("\n\n") + QObject::tr("WinGet is not available on this computer, so Install "
                                                         "Typst is unavailable. Install App Installer from the "
                                                         "Microsoft Store, or install Typst another way.");
        if (!note.isEmpty())
            info += QStringLiteral("\n\n") + note;
        box.setInformativeText(info);
        box.polishContentLayout();
        QPushButton* install = box.addButton(QObject::tr("Install Typst"), QMessageBox::AcceptRole);
        QPushButton* copy = box.addButton(QObject::tr("Copy Command"), QMessageBox::ActionRole);
        QPushButton* locateButton = box.addButton(QObject::tr("Locate Typst…"), QMessageBox::ActionRole);
        QPushButton* cancel = box.addButton(QMessageBox::Cancel);
        bindDialogKey(&box, install, Qt::Key_I);
        bindDialogKey(&box, copy, Qt::Key_O);
        bindDialogKey(&box, locateButton, Qt::Key_L);
        bindDialogKey(&box, cancel, Qt::Key_C);
        install->setEnabled(hasWinget);
        box.setDefaultButton(hasWinget ? install : locateButton);
        box.setEscapeButton(cancel);
        box.exec();

        const QAbstractButton* clicked = box.clickedButton();
        note.clear();
        if (clicked == copy) {
            QGuiApplication::clipboard()->setText(QString::fromLatin1(TypstCompiler::WingetCommand));
            note = QObject::tr("The command was copied. After running it in a terminal, choose "
                               "Install Typst: FastMD finds the new installation first.");
        } else if (clicked == locateButton) {
            const TypstCompiler::Info found = locate(parent, &note);
            if (found.isValid())
                return found;
        } else if (clicked == install) {
            // Typst may have been installed meanwhile (the copied command).
            TypstCompiler::Info found = withWaitCursor([] { return TypstCompiler::discover(); });
            if (!found.isValid())
                found = installWithWinget(parent, &note);
            if (found.isValid())
                return found;
        } else {
            return {};
        }
    }
}

}
