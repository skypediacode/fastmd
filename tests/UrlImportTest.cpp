#include "UrlImportDialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QElapsedTimer>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>

namespace {
template<class Predicate>
bool waitUntil(Predicate done)
{
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < 5000) {
        QApplication::processEvents();
        QThread::msleep(5);
    }
    return done();
}
}

// Uses the staged helper beside FastMD and a loopback-only page server.
int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost))
        return 1;
    int requests = 0;
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&] {
        auto* socket = server.nextPendingConnection();
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
            if (!socket->canReadLine())
                return;
            const auto line = socket->readLine();
            socket->readAll();
            ++requests;
            if (line.startsWith("GET /slow "))
                return;
            if (line.startsWith("GET /start "))
                socket->write("HTTP/1.1 302 Found\r\nLocation: /docs/page\r\n\r\n");
            else if (line.startsWith("GET /file "))
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/pdf\r\n\r\nPDF");
            else
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n\r\n"
                              "<nav>Menu</nav><article><p>Text <a href='ref'>Link</a></p>"
                              "<script src='/script'></script><img src='photo'></article>");
            socket->disconnectFromHost();
        });
    });
    const QString base = QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
    UrlImportDialog dialog(nullptr);
    auto* field = dialog.findChild<QLineEdit*>();
    QPushButton* submit = nullptr;
    for (auto* button : dialog.findChildren<QPushButton*>())
        if (button->isDefault())
            submit = button;
    if (!field || !submit || !dialog.findChild<QCheckBox*>()->isChecked())
        return 2;
    for (auto invalid : {"", "example.org", "file:///a", "https://user:pass@example.org", "https://bad host"}) {
        field->setText(QString::fromLatin1(invalid));
        if (submit->isEnabled())
            return 3;
    }
    field->setText(base + "/file");
    submit->click();
    if (!waitUntil([&] { return submit->isEnabled(); }) || requests != 1)
        return 4;
    field->setText(base + "/start");
    submit->click();
    if (!waitUntil([&] { return dialog.result() == QDialog::Accepted; }))
        return 5;
    const auto md = dialog.markdown();
    if (requests != 3 || !md.contains(base + "/docs/ref") || !md.contains(base + "/start")
        || md.contains("Menu") || md.contains("script")) {
        qWarning() << requests << md;
        return 6;
    }
    UrlImportDialog slow(nullptr);
    slow.findChild<QLineEdit*>()->setText(base + "/slow");
    for (auto* button : slow.findChildren<QPushButton*>())
        if (button->isDefault())
            button->click();
    if (!waitUntil([&] { return requests == 4; }))
        return 7;
    slow.reject();
    QApplication::processEvents();
    return slow.markdown().isEmpty() && slow.result() == QDialog::Rejected ? 0 : 8;
}
