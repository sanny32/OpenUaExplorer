// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file test_modules.cpp
/// \brief Tests the module framework registration and the module data API.
///

#include <QLoggingCategory>
#include <QDateTime>
#include <QSet>
#include <QSignalSpy>
#include <QString>
#include <QTest>
#include <QTimeZone>

#include "addressspacemodule.h"
#include "attributemodule.h"
#include "dataaccessmodule.h"
#include "eventsmodule.h"
#include "opcua/opcuabackend.h"
#include "opcua/qtopcuabackend.h"
#include "servicecontext.h"
#include "servicemodulemanager.h"
#include "referencemodule.h"
#include "servermodule.h"

///
/// \brief Unit tests for the module manager and built-in modules.
///
class TestModules : public QObject
{
    Q_OBJECT

private slots:
    void registersAllModules();
    void modulesHaveDistinctNamesAndCategories();
    void serverLogsSkipDiscoveryDisconnect();
    void subscribeApiReachesBackend();
    void sharedSubscriptionsStayActiveUntilLastSubscriberLeaves();
    void sharedSubscriptionsNegotiateFastestIntervalAndReleaseOnDestroy();
    void eventSubscribeApiReachesBackend();
    void eventHistoryApiReachesBackend();
    void iconApiReachesBackend();
};

namespace {

QStringList serverLogMessages;

///
/// \brief Backend that records subscribe/unsubscribe calls with their requested intervals.
///
class MonitoringRecordingBackend : public QtOpcUaBackend
{
public:
    void subscribe(const QString &nodeId, double publishingInterval) override
    {
        subscribedCalls.append({nodeId, publishingInterval});
    }

    void unsubscribe(const QString &nodeId) override
    {
        unsubscribedNodeIds.append(nodeId);
    }

    QList<QPair<QString, double>> subscribedCalls;
    QStringList unsubscribedNodeIds;
};

///
/// \brief Backend that records which nodes it is asked to read icons for.
///
class IconRecordingBackend : public QtOpcUaBackend
{
public:
    void readNodeIcons(const QStringList &nodeIds) override { iconNodeIds = nodeIds; }

    QStringList iconNodeIds;
};

///
/// \brief Captures messages emitted through the Server logging category.
///
void captureServerLogMessage(QtMsgType, const QMessageLogContext &context,
                             const QString &message)
{
    if (context.category && qstrcmp(context.category, "ouaexp.Server") == 0)
        serverLogMessages.append(message);
}

///
/// \brief Registers the six built-in modules with a manager.
/// \param manager Manager to populate.
///
void registerBuiltInModules(ServiceModuleManager &manager)
{
    manager.registerModule(new ServerModule);
    manager.registerModule(new AddressSpaceModule);
    manager.registerModule(new AttributeModule);
    manager.registerModule(new ReferenceModule);
    manager.registerModule(new DataAccessModule);
    manager.registerModule(new EventsModule);
}

} // namespace

///
/// \brief Every registered module is owned by the manager.
///
void TestModules::registersAllModules()
{
    ServiceModuleManager manager;
    registerBuiltInModules(manager);
    QCOMPARE(manager.modules().size(), 6);
}

///
/// \brief Each module exposes a distinct name and logging category.
///
void TestModules::modulesHaveDistinctNamesAndCategories()
{
    ServiceModuleManager manager;
    registerBuiltInModules(manager);

    QSet<QString> names;
    QSet<QString> categories;
    for (ServiceModule *module : manager.modules()) {
        names.insert(module->name());
        categories.insert(QString::fromLatin1(module->logCategory().categoryName()));
    }
    QCOMPARE(names.size(), 6);
    QCOMPARE(categories.size(), 6);
}

///
/// \brief Discovery completion is hidden while a real disconnect remains visible.
///
void TestModules::serverLogsSkipDiscoveryDisconnect()
{
    QtOpcUaBackend service;
    ServerModule module;
    ServiceContext context(&service, nullptr);
    module.initialize(context);

    serverLogMessages.clear();
    const QtMessageHandler previousHandler = qInstallMessageHandler(captureServerLogMessage);
    emit service.stateChanged(OpcUaConnectionState::Discovering);
    emit service.stateChanged(OpcUaConnectionState::Disconnected);
    emit service.stateChanged(OpcUaConnectionState::Connecting);
    emit service.stateChanged(OpcUaConnectionState::Connected);
    emit service.stateChanged(OpcUaConnectionState::Disconnected);
    qInstallMessageHandler(previousHandler);

    QCOMPARE(serverLogMessages,
             QStringList({
                 QStringLiteral("Connection state changed to 'Discovering'."),
                 QStringLiteral("Connection state changed to 'Connecting'."),
                 QStringLiteral("Connection state changed to 'Connected'."),
                 QStringLiteral("Connection state changed to 'Disconnected'."),
             }));
}

///
/// \brief The DataAccessModule subscribe API forwards to the backend.
///
void TestModules::subscribeApiReachesBackend()
{
    QtOpcUaBackend service;
    DataAccessModule module;
    ServiceContext context(&service, nullptr);
    module.initialize(context);

    QSignalSpy spy(&module, &DataAccessModule::monitoringFinished);
    module.subscribe(QStringLiteral("ns=2;s=Temperature"), 500.0);
    QTRY_COMPARE(spy.count(), 1);
    QCOMPARE(spy.first().at(0).toString(), QStringLiteral("ns=2;s=Temperature"));
}

///
/// \brief A node subscribed by two views stays active on the backend until both unsubscribe.
///
void TestModules::sharedSubscriptionsStayActiveUntilLastSubscriberLeaves()
{
    MonitoringRecordingBackend service;
    DataAccessModule module;
    ServiceContext context(&service, nullptr);
    module.initialize(context);

    QObject dataAccessOwner;
    QObject trendOwner;
    const QString nodeId = QStringLiteral("ns=2;s=Shared");

    QSignalSpy finishedSpy(&module, &DataAccessModule::monitoringFinished);
    QSignalSpy revisedSpy(&module, &DataAccessModule::monitoringIntervalRevised);

    module.subscribeFor(&dataAccessOwner, nodeId, 1000.0);
    QCOMPARE(service.subscribedCalls.size(), 1);
    QCOMPARE(service.subscribedCalls.first().first, nodeId);
    QCOMPARE(service.subscribedCalls.first().second, 1000.0);

    emit service.monitoringFinished(nodeId, true, true, QString());
    emit service.monitoringIntervalRevised(nodeId, 1000.0, 1000.0);
    QCOMPARE(finishedSpy.count(), 1);
    QCOMPARE(revisedSpy.count(), 1);

    module.subscribeFor(&trendOwner, nodeId, 1000.0);
    QCOMPARE(service.subscribedCalls.size(), 1);
    QCOMPARE(finishedSpy.count(), 2);
    QCOMPARE(revisedSpy.count(), 2);

    module.unsubscribeFor(&trendOwner, nodeId);
    QVERIFY(service.unsubscribedNodeIds.isEmpty());
    QVERIFY(module.isSubscribed(nodeId));
    QVERIFY(module.isSubscribedFor(&dataAccessOwner, nodeId));
    QVERIFY(!module.isSubscribedFor(&trendOwner, nodeId));

    module.unsubscribeFor(&dataAccessOwner, nodeId);
    QCOMPARE(service.unsubscribedNodeIds, QStringList{nodeId});
    QVERIFY(!module.isSubscribed(nodeId));
}

///
/// \brief Overlapping subscribers negotiate the fastest interval, release on destroy, and reset on disconnect.
///
void TestModules::sharedSubscriptionsNegotiateFastestIntervalAndReleaseOnDestroy()
{
    MonitoringRecordingBackend service;
    DataAccessModule module;
    ServiceContext context(&service, nullptr);
    module.initialize(context);

    QObject dataAccessOwner;
    auto *transientDialog = new QObject();
    const QString nodeId = QStringLiteral("ns=2;s=Pressure");

    module.subscribeFor(&dataAccessOwner, nodeId, 1000.0);
    QCOMPARE(service.subscribedCalls.size(), 1);
    QCOMPARE(service.subscribedCalls.last().second, 1000.0);

    module.subscribeFor(transientDialog, nodeId, 250.0);
    QCOMPARE(service.subscribedCalls.size(), 2);
    QCOMPARE(service.subscribedCalls.last().second, 250.0);

    delete transientDialog;
    QCoreApplication::processEvents();
    QVERIFY(service.unsubscribedNodeIds.isEmpty());
    QCOMPARE(service.subscribedCalls.size(), 3);
    QCOMPARE(service.subscribedCalls.last().second, 1000.0);

    emit service.stateChanged(OpcUaConnectionState::Disconnected);
    QVERIFY(!module.isSubscribed(nodeId));

    module.subscribeFor(&dataAccessOwner, nodeId, 1000.0);
    QCOMPARE(service.subscribedCalls.size(), 4);
}

///
/// \brief The EventsModule subscribe API forwards to the backend.
///
void TestModules::eventSubscribeApiReachesBackend()
{
    QtOpcUaBackend service;
    EventsModule module;
    ServiceContext context(&service, nullptr);
    module.initialize(context);

    QSignalSpy spy(&module, &EventsModule::eventMonitoringFinished);
    module.subscribeEvents(QStringLiteral("ns=0;i=2253"), 500.0);
    QTRY_COMPARE(spy.count(), 1);
    QCOMPARE(spy.first().at(0).toString(), QStringLiteral("ns=0;i=2253"));
}

///
/// \brief The EventsModule event history API forwards to the backend.
///
void TestModules::eventHistoryApiReachesBackend()
{
    QtOpcUaBackend service;
    EventsModule module;
    ServiceContext context(&service, nullptr);
    module.initialize(context);

    QSignalSpy spy(&module, &EventsModule::eventsHistoryReady);
    module.readHistory(QStringLiteral("ns=0;i=2253"),
                       QDateTime(QDate(2026, 6, 25), QTime(12, 0), QTimeZone::UTC),
                       QDateTime(QDate(2026, 6, 25), QTime(13, 0), QTimeZone::UTC),
                       1000);
    QTRY_COMPARE(spy.count(), 1);
    QCOMPARE(spy.first().at(0).toString(), QStringLiteral("ns=0;i=2253"));
}

///
/// \brief The AddressSpaceModule icon API forwards to the backend and relays the icons it reads.
///
void TestModules::iconApiReachesBackend()
{
    IconRecordingBackend service;
    AddressSpaceModule module;
    ServiceContext context(&service, nullptr);
    module.initialize(context);
    QSignalSpy spy(&module, &AddressSpaceModule::iconReady);

    module.readIcons({QStringLiteral("ns=2;s=Level"), QStringLiteral("ns=2;s=Pump")});
    emit service.nodeIconRead(QStringLiteral("ns=2;s=Level"), QByteArrayLiteral("png"));

    QCOMPARE(service.iconNodeIds, QStringList({QStringLiteral("ns=2;s=Level"), QStringLiteral("ns=2;s=Pump")}));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.first().at(0).toString(), QStringLiteral("ns=2;s=Level"));
    QCOMPARE(spy.first().at(1).toByteArray(), QByteArrayLiteral("png"));
}

QTEST_MAIN(TestModules)

#include "test_modules.moc"
