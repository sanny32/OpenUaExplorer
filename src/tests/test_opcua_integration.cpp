// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file test_opcua_integration.cpp
/// \brief Drives OpcUaBackend against a real (Python asyncua) OPC UA server.
///
/// The server is launched as a child process (tools/opcua_test_server.py). When
/// Python or the asyncua package is unavailable, or no OPC UA backend is
/// installed, the whole case skips itself so it stays CI-friendly.
///

#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QSet>
#include <QSignalSpy>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>

#include <QtOpcUa/qopcuatype.h>

#include <QOpcUaGenericStructValue>

#include "formatters/attributeformatter.h"
#include "opcua/connectionprofile.h"
#include "opcua/nodesetcrawler.h"
#include "opcua/opcuabackend.h"
#include "opcua/qtopcuabackend.h"
#include "opcua/opcuatypes.h"
#include "opcuatestserver.h"

namespace {

///
/// \brief Spins the event loop until the service reaches \a target or times out.
///
bool waitForState(const OpcUaBackend &service, OpcUaConnectionState target,
                  int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (service.state() == target)
            return true;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QTest::qWait(20);
    }
    return service.state() == target;
}

///
/// \brief The answer variable and its Icon property must be counted before either is exported.
///
void verifyExportProgress(QtOpcUaBackend &service, const ConnectionProfile &profile,
                          const QString &nodeId)
{
    QTemporaryDir directory;
    const auto path = directory.filePath("answer.xml");
    QScopedPointer<NodeSetCrawler> job(service.createNodeSetCrawler(nullptr));
    QSignalSpy progress(job.data(), &NodeSetCrawler::progress);
    QSignalSpy finished(job.data(), &NodeSetCrawler::finished);
    NodeSet::Options options;
    options.rootId = nodeId;
    options.rootPath = "Objects/TheAnswer";
    options.values = true;
    job->start(options, path);
    QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 15000);
    QCOMPARE(finished.first().first().toString(), QString());
    QVERIFY(progress.size() >= 4);
    QCOMPARE(progress.first().at(1).toInt(), 0);
    int previous = -1;
    int found = 0;
    for (const auto &event : progress) {
        const int processed = event.at(0).toInt();
        const int total = event.at(1).toInt();
        if (total == 0) {
            QCOMPARE(previous, -1);
            found = processed;
            continue;
        }
        QCOMPARE(found, 2);
        QCOMPARE(total, found);
        QCOMPARE(processed, previous + 1);
        previous = processed;
        if (processed == 1)
            QCOMPARE(event.at(2).toString(), QString("Objects/TheAnswer/Icon"));
    }
    QCOMPARE(previous, 2);
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const auto xml = file.readAll();
    QCOMPARE(xml.count("<UAVariable "), 2);
    QVERIFY(xml.contains("<uax:Double>42</uax:Double>"));

    QScopedPointer<NodeSetCrawler> failed(service.createNodeSetCrawler(nullptr));
    QSignalSpy steps(failed.data(), &NodeSetCrawler::progress);
    QSignalSpy error(failed.data(), &NodeSetCrawler::finished);
    failed->start(options, directory.filePath("missing/answer.xml"));
    QTRY_COMPARE_WITH_TIMEOUT(error.size(), 1, 15000);
    QVERIFY(!error.first().first().toString().isEmpty());
    QVERIFY(!steps.isEmpty());
    QCOMPARE(steps.last().at(0).toInt(), 1);
    QCOMPARE(steps.last().at(1).toInt(), 2);

    file.close();
    QScopedPointer<NodeSetCrawler> busy(service.createNodeSetCrawler(nullptr));
    QSignalSpy rejected(busy.data(), &NodeSetCrawler::finished);
    options.rootId = nodeId + ".busy";
    busy->start(options, path);
    QTRY_COMPARE_WITH_TIMEOUT(rejected.size(), 1, 15000);
    const auto message = rejected.first().first().toString();
    QVERIFY(message.contains(options.rootId));
    QVERIFY(message.contains("BadTooManyOperations"));
    QCOMPARE(service.state(), OpcUaConnectionState::Connected);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), xml);
    file.close();

    // Dropping the session mid-crawl pauses the job until the client reconnects and then finishes.
    const auto resumedPath = directory.filePath("resumed.xml");
    QScopedPointer<NodeSetCrawler> resumed(service.createNodeSetCrawler(nullptr));
    QSignalSpy waiting(resumed.data(), &NodeSetCrawler::waitingForReconnect);
    QSignalSpy resumedFinished(resumed.data(), &NodeSetCrawler::finished);
    options.rootId = nodeId;
    bool dropped = false;
    QObject::connect(resumed.data(), &NodeSetCrawler::progress, resumed.data(),
                     [&service, &dropped](int, int, const QString &) {
        if (!dropped) {
            dropped = true;
            service.disconnectFromEndpoint();
        }
    });
    resumed->start(options, resumedPath);
    QTRY_COMPARE_WITH_TIMEOUT(waiting.size(), 1, 15000);
    QCOMPARE(waiting.first().first().toBool(), true);
    QVERIFY(resumedFinished.isEmpty());
    QVERIFY(waitForState(service, OpcUaConnectionState::Disconnected, 15000));
    service.connectToEndpoint(profile, QString(), QString());
    QVERIFY2(waitForState(service, OpcUaConnectionState::Connected, 15000),
             qPrintable(service.lastError()));
    QTRY_COMPARE_WITH_TIMEOUT(resumedFinished.size(), 1, 15000);
    QCOMPARE(resumedFinished.first().first().toString(), QString());
    QCOMPARE(waiting.size(), 2);
    QCOMPARE(waiting.last().first().toBool(), false);
    QFile resumedFile(resumedPath);
    QVERIFY(resumedFile.open(QIODevice::ReadOnly));
    QCOMPARE(resumedFile.readAll(), xml);
}

} // namespace

///
/// \brief End-to-end client tests against a live asyncua server.
///
class TestOpcUaIntegration : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void discoverConnectBrowseReadWrite();
    void decodesStructuresOfAConfiguredServer();
    void connectsWithAClientDefinedSessionName();
    void findServersListsTheRunningServer();

private:
    OpcUaTestServer _server;
    QString _endpoint;
    QString _nodeId;
    QString _counterNodeId;
    QString _qualifiedNameNodeId;
    QString _rangeNodeId;
    QString _methodNodeId;
    QString _objectsNodeId;
};

///
/// \brief Launches the Python OPC UA server and waits for it to advertise itself.
///
void TestOpcUaIntegration::initTestCase()
{
    QString skipReason;
    if (!_server.start({QStringLiteral("--port"), QStringLiteral("48401"),
                        QStringLiteral("--browse-overload")}, &skipReason))
        QSKIP(qPrintable(skipReason));

    _endpoint = _server.endpoint();
    _nodeId = _server.nodeId();
    _counterNodeId = _server.counterNodeId();
    _qualifiedNameNodeId = _server.qualifiedNameNodeId();
    _rangeNodeId = _server.rangeNodeId();
    _methodNodeId = _server.methodNodeId();
    _objectsNodeId = _server.objectsNodeId();
}

///
/// \brief Stops the server process.
///
void TestOpcUaIntegration::cleanupTestCase()
{
    _server.stop();
}

///
/// \brief Discovers, connects, browses, reads, writes and disconnects.
///
void TestOpcUaIntegration::discoverConnectBrowseReadWrite()
{
    QtOpcUaBackend service;
    if (!service.isAvailable())
        QSKIP("No OPC UA backend is available.");

    // 1. Discover endpoints.
    QSignalSpy discoverSpy(&service, &OpcUaBackend::endpointsDiscovered);
    service.discoverEndpoints(_endpoint, QStringLiteral("open62541"), 10000);
    QVERIFY(discoverSpy.wait(15000));
    const QList<QVariant> discoverArgs = discoverSpy.takeFirst();
    QVERIFY2(discoverArgs.at(1).toString().isEmpty(),
             qPrintable(discoverArgs.at(1).toString()));
    const auto endpoints = discoverArgs.at(0).value<QList<EndpointInfo>>();
    QVERIFY(!endpoints.isEmpty());

    // Pick the unsecured, anonymous endpoint.
    EndpointInfo chosen;
    bool found = false;
    for (const EndpointInfo &endpoint : endpoints) {
        if (endpoint.securityPolicy.endsWith(QStringLiteral("#None"))
            && endpoint.supportsAnonymous) {
            chosen = endpoint;
            found = true;
            break;
        }
    }
    QVERIFY2(found, "No unsecured anonymous endpoint was advertised.");

    // 2. Connect.
    ConnectionProfile profile;
    profile.endpointUrl = chosen.endpointUrl;
    profile.securityPolicy = chosen.securityPolicy;
    profile.securityMode = chosen.securityModeValue;
    profile.authentication = ConnectionProfile::Authentication::Anonymous;
    service.connectToEndpoint(profile, QString(), QString());
    QVERIFY2(waitForState(service, OpcUaConnectionState::Connected, 15000),
             qPrintable(service.lastError()));

    verifyExportProgress(service, profile, _nodeId);

    // 3. Browse the Objects folder and find our variable.
    QSignalSpy browseSpy(&service, &OpcUaBackend::browseFinished);
    service.browse(QStringLiteral("ns=0;i=85"));
    QVERIFY(browseSpy.wait(15000));
    const QList<QVariant> browseArgs = browseSpy.takeFirst();
    QVERIFY2(browseArgs.at(2).toString().isEmpty(),
             qPrintable(browseArgs.at(2).toString()));
    const auto children = browseArgs.at(1).value<QVector<OpcUaNodeInfo>>();
    bool hasNode = false;
    for (const OpcUaNodeInfo &child : children)
        hasNode |= child.nodeId == _nodeId;
    QVERIFY2(hasNode, "The test variable was not found while browsing Objects.");

    QSignalSpy referencesSpy(&service, &OpcUaBackend::referencesBrowseFinished);
    service.browseReferences(_nodeId);
    QVERIFY(referencesSpy.wait(15000));
    const QList<QVariant> referencesArgs = referencesSpy.takeFirst();
    QVERIFY2(referencesArgs.at(2).toString().isEmpty(),
             qPrintable(referencesArgs.at(2).toString()));
    QVERIFY(!referencesArgs.at(1).value<QVector<OpcUaNodeInfo>>().isEmpty());

    // 3b. Read the full attribute set (drives the readNode formatting path).
    QSignalSpy detailsSpy(&service, &OpcUaBackend::nodeDetailsReady);
    service.readNode(_nodeId);
    QVERIFY(detailsSpy.wait(15000));
    const QList<QVariant> detailsArgs = detailsSpy.takeFirst();
    QVERIFY2(detailsArgs.at(1).toString().isEmpty(),
             qPrintable(detailsArgs.at(1).toString()));
    const auto details = detailsArgs.at(0).value<OpcUaNodeDetails>();
    QCOMPARE(details.nodeId, _nodeId);
    QVERIFY(!details.attributes.isEmpty());

    // 3c. Attribute reads issued back to back must not supersede each other: adding a
    //     whole folder at once reads every dropped node before any answer arrives.
    const QStringList concurrentNodeIds{
        _nodeId,
        QStringLiteral("ns=0;i=2255"),
        QStringLiteral("ns=0;i=2258"),
        QStringLiteral("ns=0;i=2259"),
    };
    QSignalSpy concurrentSpy(&service, &OpcUaBackend::nodeDetailsReady);
    for (const QString &nodeId : concurrentNodeIds)
        service.readNode(nodeId);
    while (concurrentSpy.size() < concurrentNodeIds.size() && concurrentSpy.wait(15000)) { }
    QCOMPARE(concurrentSpy.size(), concurrentNodeIds.size());
    QSet<QString> answeredNodeIds;
    for (const QList<QVariant> &args : concurrentSpy) {
        QVERIFY2(args.at(1).toString().isEmpty(), qPrintable(args.at(1).toString()));
        answeredNodeIds.insert(args.at(0).value<OpcUaNodeDetails>().nodeId);
    }
    QCOMPARE(answeredNodeIds,
             QSet<QString>(concurrentNodeIds.cbegin(), concurrentNodeIds.cend()));

    // 3d. Read the Icon property: the answer has a PNG one, the counter none.
    QSignalSpy iconSpy(&service, &OpcUaBackend::nodeIconRead);
    service.readNodeIcons({_nodeId, _counterNodeId});
    QVERIFY(iconSpy.wait(15000));
    QTest::qWait(500);
    QCOMPARE(iconSpy.size(), 1);
    QCOMPARE(iconSpy.first().at(0).toString(), _nodeId);
    QVERIFY(iconSpy.first().at(1).toByteArray().startsWith("\x89PNG"));

    // 4. Read the initial value (42).
    QSignalSpy readSpy(&service, &OpcUaBackend::dataValuesReady);
    service.readValues({_nodeId});
    QVERIFY(readSpy.wait(15000));
    const auto initial = readSpy.takeFirst().at(0).value<QVector<OpcUaDataValue>>();
    QCOMPARE(initial.size(), 1);
    QCOMPARE(initial.first().value.toDouble(), 42.0);

    // 4b. Read the values Qt carries in classes of their own: they reach the UI as text
    //     only because the formatter knows them; QVariant::toString() leaves them empty.
    QVERIFY(!_qualifiedNameNodeId.isEmpty());
    QVERIFY(!_rangeNodeId.isEmpty());
    QSignalSpy typedReadSpy(&service, &OpcUaBackend::dataValuesReady);
    service.readValues({_qualifiedNameNodeId, _rangeNodeId});
    QVERIFY(typedReadSpy.wait(15000));
    const auto typedValues = typedReadSpy.takeFirst().at(0).value<QVector<OpcUaDataValue>>();
    QCOMPARE(typedValues.size(), 2);
    QCOMPARE(OpcUaFormat::displayValue(typedValues.at(0).value),
             QStringLiteral("2, \"Red\""));
    QCOMPARE(OpcUaFormat::displayValue(typedValues.at(1).value),
             QStringLiteral("Range {Low: 0, High: 100}"));

    // 5. Write a new value (99).
    QSignalSpy writeSpy(&service, &OpcUaBackend::writeFinished);
    service.writeValue(_nodeId, 99.0, static_cast<int>(QOpcUa::Types::Double));
    QVERIFY(writeSpy.wait(15000));
    const QList<QVariant> writeArgs = writeSpy.takeFirst();
    QVERIFY2(writeArgs.at(1).toBool(), qPrintable(writeArgs.at(2).toString()));

    // 6. Read it back (99).
    QSignalSpy readBackSpy(&service, &OpcUaBackend::dataValuesReady);
    service.readValues({_nodeId});
    QVERIFY(readBackSpy.wait(15000));
    const auto updated = readBackSpy.takeFirst().at(0).value<QVector<OpcUaDataValue>>();
    QCOMPARE(updated.size(), 1);
    QCOMPARE(updated.first().value.toDouble(), 99.0);

    // 7. Read the server namespace table.
    QSignalSpy namespacesSpy(&service, &OpcUaBackend::namespacesReady);
    service.requestNamespaces();
    QVERIFY(namespacesSpy.wait(15000));
    const QList<QVariant> namespacesArgs = namespacesSpy.takeFirst();
    QVERIFY2(namespacesArgs.at(1).toString().isEmpty(),
             qPrintable(namespacesArgs.at(1).toString()));
    QVERIFY(!namespacesArgs.at(0).toStringList().isEmpty());

    // 8. Crawl the address space for per-namespace node counts.
    QSignalSpy statsSpy(&service, &OpcUaBackend::namespaceStatisticsReady);
    service.requestNamespaceStatistics();
    QVERIFY(statsSpy.wait(30000));
    QVERIFY2(statsSpy.takeFirst().at(1).toString().isEmpty(),
             "namespace statistics reported an error");

    // 9. Monitor the changing counter, receive a data change, then stop.
    QVERIFY(!_counterNodeId.isEmpty());
    QSignalSpy monitorSpy(&service, &OpcUaBackend::monitoringFinished);
    QSignalSpy counterDataSpy(&service, &OpcUaBackend::dataValuesReady);
    service.subscribe(_counterNodeId, 200.0);
    QVERIFY(monitorSpy.wait(15000));
    const QList<QVariant> monitorArgs = monitorSpy.takeFirst();
    QCOMPARE(monitorArgs.at(0).toString(), _counterNodeId);
    QVERIFY(monitorArgs.at(1).toBool());
    QVERIFY2(monitorArgs.at(2).toBool(), qPrintable(monitorArgs.at(3).toString()));
    QVERIFY(counterDataSpy.wait(15000)); // the counter ticks ~5x/s

    QSignalSpy unsubscribeSpy(&service, &OpcUaBackend::monitoringFinished);
    service.unsubscribe(_counterNodeId);
    QVERIFY(unsubscribeSpy.wait(15000));
    QVERIFY(!unsubscribeSpy.takeFirst().at(1).toBool());

    // 10. Read a method's argument metadata and call it (6 * 7 = 42).
    QVERIFY(!_methodNodeId.isEmpty() && !_objectsNodeId.isEmpty());
    QSignalSpy methodInfoSpy(&service, &OpcUaBackend::methodInfoReady);
    service.readMethodInfo(_methodNodeId);
    QVERIFY(methodInfoSpy.wait(15000));
    QVERIFY2(methodInfoSpy.takeFirst().at(3).toString().isEmpty(),
             "reading method info reported an error");

    QSignalSpy methodCallSpy(&service, &OpcUaBackend::methodCallFinished);
    service.callMethod(_objectsNodeId, _methodNodeId, {6.0, 7.0},
                       {static_cast<int>(QOpcUa::Types::Double),
                        static_cast<int>(QOpcUa::Types::Double)});
    QVERIFY(methodCallSpy.wait(15000));
    const QList<QVariant> methodCallArgs = methodCallSpy.takeFirst();
    QVERIFY2(methodCallArgs.at(2).toBool(), qPrintable(methodCallArgs.at(3).toString()));
    QCOMPARE(methodCallArgs.at(1).toDouble(), 42.0);

    // 11. Drive the raw-history read path (the server keeps no history, so the
    //     result may be empty; this exercises the client request/response code).
    QSignalSpy historySpy(&service, &OpcUaBackend::historyDataReady);
    service.readHistoryRaw(_counterNodeId, QDateTime::currentDateTimeUtc().addSecs(-60),
                           QDateTime::currentDateTimeUtc(), 100);
    QVERIFY(historySpy.wait(15000));

    // 12. Disconnect.
    service.disconnectFromEndpoint();
    QVERIFY(waitForState(service, OpcUaConnectionState::Disconnected, 10000));
}

///
/// \brief Decodes a custom structure of a server named through the environment.
///
/// The Python test server publishes no readable type definitions, so a server that does
/// has to be pointed at by hand: OUAEXP_TEST_STRUCT_ENDPOINT and OUAEXP_TEST_STRUCT_NODE
/// (verified against opc.tcp://opcua.demo-this.com:51210/UA/SampleServer, ns=2;i=10239).
///
void TestOpcUaIntegration::decodesStructuresOfAConfiguredServer()
{
    const QString endpointUrl = qEnvironmentVariable("OUAEXP_TEST_STRUCT_ENDPOINT");
    const QString nodeId = qEnvironmentVariable("OUAEXP_TEST_STRUCT_NODE");
    if (endpointUrl.isEmpty() || nodeId.isEmpty())
        QSKIP("Set OUAEXP_TEST_STRUCT_ENDPOINT and OUAEXP_TEST_STRUCT_NODE to run this test.");

    QtOpcUaBackend service;
    if (!service.isAvailable())
        QSKIP("No OPC UA backend is available.");

    QSignalSpy discoverSpy(&service, &OpcUaBackend::endpointsDiscovered);
    service.discoverEndpoints(endpointUrl, QStringLiteral("open62541"), 15000);
    QVERIFY(discoverSpy.wait(20000));
    const auto endpoints = discoverSpy.takeFirst().at(0).value<QList<EndpointInfo>>();
    EndpointInfo chosen;
    bool found = false;
    for (const EndpointInfo &endpoint : endpoints) {
        if (endpoint.securityPolicy.endsWith(QStringLiteral("#None"))
            && endpoint.supportsAnonymous) {
            chosen = endpoint;
            found = true;
            break;
        }
    }
    QVERIFY2(found, "No unsecured anonymous endpoint was advertised.");

    ConnectionProfile profile;
    profile.endpointUrl = chosen.endpointUrl;
    profile.securityPolicy = chosen.securityPolicy;
    profile.securityMode = chosen.securityModeValue;
    profile.authentication = ConnectionProfile::Authentication::Anonymous;
    service.connectToEndpoint(profile, QString(), QString());
    QVERIFY2(waitForState(service, OpcUaConnectionState::Connected, 20000),
             qPrintable(service.lastError()));

    // Reading the type definitions browses the whole DataType tree, so the first reads
    // still answer with an opaque structure.
    QVariant value;
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 60000
           && value.userType() != qMetaTypeId<QOpcUaGenericStructValue>()) {
        QSignalSpy readSpy(&service, &OpcUaBackend::dataValuesReady);
        service.readValues({nodeId});
        QVERIFY(readSpy.wait(20000));
        const auto values = readSpy.takeFirst().at(0).value<QVector<OpcUaDataValue>>();
        QCOMPARE(values.size(), 1);
        value = values.first().value;
        if (value.userType() != qMetaTypeId<QOpcUaGenericStructValue>())
            QTest::qWait(2000);
    }

    QCOMPARE(value.userType(), qMetaTypeId<QOpcUaGenericStructValue>());
    const auto decoded = value.value<QOpcUaGenericStructValue>();
    QVERIFY(!decoded.typeName().isEmpty());
    QVERIFY(!decoded.fields().isEmpty());
    QVERIFY(OpcUaFormat::displayValue(value).startsWith(decoded.typeName()));

    service.disconnectFromEndpoint();
    QVERIFY(waitForState(service, OpcUaConnectionState::Disconnected, 10000));
}

///
/// \brief Connects with the session name from the profile and reads through that session.
///
/// The backend patch names the session after the profile, falling back to the application
/// name: Qt OPC UA itself sends none at all, which leaves open62541 putting a null
/// SessionName into CreateSession that strict servers fault the request on.
///
void TestOpcUaIntegration::connectsWithAClientDefinedSessionName()
{
    QtOpcUaBackend service;
    if (!service.isAvailable())
        QSKIP("No OPC UA backend is available.");

    QSignalSpy discoverSpy(&service, &OpcUaBackend::endpointsDiscovered);
    service.discoverEndpoints(_endpoint, QStringLiteral("open62541"), 10000);
    QVERIFY(discoverSpy.wait(15000));
    const QList<QVariant> discoverArgs = discoverSpy.takeFirst();
    QVERIFY2(discoverArgs.at(1).toString().isEmpty(), qPrintable(discoverArgs.at(1).toString()));

    EndpointInfo chosen;
    bool found = false;
    for (const EndpointInfo &endpoint : discoverArgs.at(0).value<QList<EndpointInfo>>()) {
        if (endpoint.securityPolicy.endsWith(QStringLiteral("#None"))
            && endpoint.supportsAnonymous) {
            chosen = endpoint;
            found = true;
            break;
        }
    }
    QVERIFY2(found, "No unsecured anonymous endpoint was advertised.");

    ConnectionProfile profile;
    profile.endpointUrl = chosen.endpointUrl;
    profile.securityPolicy = chosen.securityPolicy;
    profile.securityMode = chosen.securityModeValue;
    profile.authentication = ConnectionProfile::Authentication::Anonymous;
    profile.sessionName = QStringLiteral("OuaExp Integration Session");
    service.connectToEndpoint(profile, QString(), QString());
    QVERIFY2(waitForState(service, OpcUaConnectionState::Connected, 15000),
             qPrintable(service.lastError()));

    // The value itself is whatever an earlier test wrote; that the read succeeds at all is
    // what proves the session the server created for this name is usable.
    QSignalSpy readSpy(&service, &OpcUaBackend::dataValuesReady);
    service.readValues({_nodeId});
    QVERIFY(readSpy.wait(15000));
    const auto values = readSpy.takeFirst().at(0).value<QVector<OpcUaDataValue>>();
    QCOMPARE(values.size(), 1);
    QVERIFY(!values.first().value.isNull());

    service.disconnectFromEndpoint();
    QVERIFY(waitForState(service, OpcUaConnectionState::Disconnected, 10000));
}

///
/// \brief Asks the running server for its FindServers list and inspects the entry.
///
/// Every OPC UA server answers FindServers on its own discovery endpoint by
/// describing itself, so no separate Local Discovery Server is needed here.
///
void TestOpcUaIntegration::findServersListsTheRunningServer()
{
    QtOpcUaBackend service;
    if (!service.isAvailable())
        QSKIP("No OPC UA backend is available.");

    QSignalSpy serversSpy(&service, &OpcUaBackend::serversDiscovered);
    service.findServers(_endpoint, QStringLiteral("open62541"), 10000);
    QVERIFY(serversSpy.wait(15000));

    const QList<QVariant> arguments = serversSpy.takeFirst();
    QVERIFY2(arguments.at(1).toString().isEmpty(), qPrintable(arguments.at(1).toString()));
    const auto servers = arguments.at(0).value<QList<ServerInfo>>();
    QVERIFY(!servers.isEmpty());

    const ServerInfo &server = servers.constFirst();
    QVERIFY(!server.applicationUri.isEmpty());
    QVERIFY(!server.discoveryUrls.isEmpty());
    QVERIFY(server.applicationType == OpcUaApplicationType::Server
            || server.applicationType == OpcUaApplicationType::ClientAndServer);
    QCOMPARE(service.state(), OpcUaConnectionState::Disconnected);
}

QTEST_GUILESS_MAIN(TestOpcUaIntegration)

#include "test_opcua_integration.moc"
