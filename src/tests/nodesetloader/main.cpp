// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file main.cpp
/// \brief Optional OpenUaSim peer for the NodeSet round-trip test.
///

#include <QCoreApplication>
#include <QTimer>
#include <QUaServer>

#include "server/nodesetloader.h"
#include "server/simserver.h"

///
/// \brief Imports one model and optionally serves it on loopback for the exporter.
///
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    SimServer server;
    NodeSetLoader loader(server);
    QString error;
    if (!loader.load(args.value(1), &error)) {
        qWarning() << error;
        return 1;
    }
    if (!args.contains("--serve"))
        return 0;
    auto *ua = server.uaServer();
    ua->setPort(48973);
    ua->setHostname("127.0.0.1");
    if (!ua->start())
        return 2;
    qInfo() << "READY";
    QTimer::singleShot(60000, &app, &QCoreApplication::quit);
    return app.exec();
}
