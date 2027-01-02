// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file test_dataaccesscoordinator_actions.cpp
/// \brief Tests DataAccessCoordinator action and monitoring state.
///

#include <QInputDialog>
#include <QMenu>
#include <QTest>
#include <QToolButton>

#include "test_dataaccesscoordinator_support.h"
#include "widgets/trendgraphwidget.h"

namespace {

///
/// \brief Supplies successive attempts to the modal NodeId prompt, cancelling on exhaustion.
/// \param attempts Values to submit in order.
///
void enterNodeIds(QStringList attempts)
{
    auto *dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
    QVERIFY(dialog);
    if (attempts.isEmpty()) {
        dialog->reject();
        return;
    }
    dialog->setTextValue(attempts.takeFirst());
    QTimer::singleShot(0, dialog, [attempts] { enterNodeIds(attempts); });
    dialog->accept();
}

} // namespace

///
/// \brief Tests the related behavior in an isolated Qt Test executable.
///
class TestDataAccessCoordinatorActions : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanup();
    void detailsReadyEnablesSelectionActions();
    void clearedSelectionDisablesActions();
    void disconnectedClientKeepsMonitoringDisabled();
    void subscribeSelectedMarksNodePending();
    void monitoringResultTogglesActions();
    void removingFromTrendKeepsDataAccessSubscription();
    void removingFromDataAccessKeepsTrendSubscription();
    void subscribingTrendDoesNotMarkUnsubscribedDataAccessRow();
    void clearRuntimeStateResetsMonitoring();
    void offlineKeepsTheCollectedRows();
    void manualNodeWithoutSelection();
    void invalidNodeIdThenCancel();
    void manualNodeRejected_data();
    void manualNodeRejected();

private:
    QTemporaryDir _settingsDirectory;
};

///
/// \brief Routes QSettings to a throwaway directory so tests never touch real configuration.
///
void TestDataAccessCoordinatorActions::initTestCase()
{
    QVERIFY(_settingsDirectory.isValid());
    QCoreApplication::setOrganizationName(QStringLiteral("OpenUaExplorerTests"));
    QCoreApplication::setApplicationName(QStringLiteral("OpenUaExplorerTests"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                       _settingsDirectory.path());
}

///
/// \brief Clears stored settings between tests to keep them independent.
///
void TestDataAccessCoordinatorActions::cleanup()
{
    SettingsStore settings;
    settings.clear();
}

///
/// \brief Details for a connected writable variable enable the matching actions.
///
void TestDataAccessCoordinatorActions::detailsReadyEnablesSelectionActions()
{
    CoordinatorHarness harness;
    harness.backend.setState(OpcUaConnectionState::Connected);
    harness.publishWritableVariable(QStringLiteral("ns=2;s=Demo"));

    QVERIFY(harness.actions.read->isEnabled());
    QVERIFY(harness.actions.readSelected->isEnabled());
    QVERIFY(harness.actions.write->isEnabled());
    QVERIFY(harness.actions.writeValue->isEnabled());
    QVERIFY(harness.actions.addToDataAccess->isEnabled());
    QVERIFY(harness.actions.subscribe->isEnabled());
    QVERIFY(!harness.actions.unsubscribe->isEnabled());
    QCOMPARE(harness.actions.readDataHistory->isEnabled(), OpcUa::isHistoryReadSupported());
}

///
/// \brief Clearing the selection disables every selected-node action.
///
void TestDataAccessCoordinatorActions::clearedSelectionDisablesActions()
{
    CoordinatorHarness harness;
    harness.backend.setState(OpcUaConnectionState::Connected);
    harness.publishWritableVariable(QStringLiteral("ns=2;s=Demo"));

    harness.selection.clear();

    QVERIFY(!harness.actions.read->isEnabled());
    QVERIFY(!harness.actions.readSelected->isEnabled());
    QVERIFY(!harness.actions.write->isEnabled());
    QVERIFY(!harness.actions.writeValue->isEnabled());
    QVERIFY(!harness.actions.addToDataAccess->isEnabled());
    QVERIFY(!harness.actions.subscribe->isEnabled());
    QVERIFY(!harness.actions.unsubscribe->isEnabled());
    QVERIFY(!harness.actions.readDataHistory->isEnabled());
    QVERIFY(!harness.actions.readEventsHistory->isEnabled());
}

///
/// \brief Without a connection the monitoring actions stay disabled even with details.
///
void TestDataAccessCoordinatorActions::disconnectedClientKeepsMonitoringDisabled()
{
    CoordinatorHarness harness;
    harness.publishWritableVariable(QStringLiteral("ns=2;s=Demo"));

    QVERIFY(!harness.actions.subscribe->isEnabled());
    QVERIFY(!harness.actions.unsubscribe->isEnabled());
}

///
/// \brief Subscribing marks the node pending and disables both monitoring actions.
///
void TestDataAccessCoordinatorActions::subscribeSelectedMarksNodePending()
{
    CoordinatorHarness harness;
    harness.backend.setState(OpcUaConnectionState::Connected);
    const QString nodeId = QStringLiteral("ns=2;s=Demo");
    harness.publishWritableVariable(nodeId);

    harness.coordinator->subscribeSelected();

    QCOMPARE(harness.backend.subscribedNodeIds, QStringList{nodeId});
    QVERIFY(!harness.actions.subscribe->isEnabled());
    QVERIFY(!harness.actions.unsubscribe->isEnabled());
    QVERIFY(harness.actions.clearDataAccess->isEnabled());
}

///
/// \brief A monitoring result enables the matching subscribe/unsubscribe action.
///
void TestDataAccessCoordinatorActions::monitoringResultTogglesActions()
{
    CoordinatorHarness harness;
    harness.backend.setState(OpcUaConnectionState::Connected);
    const QString nodeId = QStringLiteral("ns=2;s=Demo");
    harness.publishWritableVariable(nodeId);
    harness.coordinator->subscribeSelected();

    emit harness.backend.monitoringFinished(nodeId, true, true, QString());

    QVERIFY(!harness.actions.subscribe->isEnabled());
    QVERIFY(harness.actions.unsubscribe->isEnabled());

    harness.coordinator->unsubscribeSelected();
    QCOMPARE(harness.backend.unsubscribedNodeIds, QStringList{nodeId});
    emit harness.backend.monitoringFinished(nodeId, false, true, QString());

    QVERIFY(harness.actions.subscribe->isEnabled());
    QVERIFY(!harness.actions.unsubscribe->isEnabled());
}

///
/// \brief Removing a signal from Trends keeps its active subscription in Data Access.
///
void TestDataAccessCoordinatorActions::removingFromTrendKeepsDataAccessSubscription()
{
    CoordinatorHarness harness;
    harness.backend.setState(OpcUaConnectionState::Connected);
    const QString nodeId = QStringLiteral("ns=2;s=Shared");
    harness.publishWritableVariable(nodeId);

    harness.coordinator->subscribeSelected();
    emit harness.backend.monitoringFinished(nodeId, true, true, QString());
    emit harness.backend.monitoringIntervalRevised(nodeId, 1000.0, 1000.0);

    harness.trendPanel.addNode(nodeId, QStringLiteral("Shared"));
    QCOMPARE(harness.backend.subscribedNodeIds, QStringList{nodeId});

    auto *chart = harness.trendPanel.findChild<TrendGraphWidget *>();
    QVERIFY(chart);
    chart->removeNode(nodeId);
    QVERIFY(harness.backend.unsubscribedNodeIds.isEmpty());
    QVERIFY(harness.dataAccess.isSubscribed(nodeId));
    QVERIFY(harness.dataAccess.isSubscribedFor(harness.dataView.dataAccess(), nodeId));
    QCOMPARE(harness.dataView.dataAccess()->monitoredNodes().size(), 1);
    QVERIFY(!harness.dataView.dataAccess()->monitoredNodes().first().subscriptionName.isEmpty());

    harness.coordinator->unsubscribeSelected();
    QCOMPARE(harness.backend.unsubscribedNodeIds, QStringList{nodeId});
}

///
/// \brief Removing a signal from Data Access keeps its active subscription for Trends.
///
void TestDataAccessCoordinatorActions::removingFromDataAccessKeepsTrendSubscription()
{
    CoordinatorHarness harness;
    harness.backend.setState(OpcUaConnectionState::Connected);
    const QString nodeId = QStringLiteral("ns=2;s=Shared");
    harness.publishWritableVariable(nodeId);

    harness.coordinator->subscribeSelected();
    emit harness.backend.monitoringFinished(nodeId, true, true, QString());
    harness.trendPanel.addNode(nodeId, QStringLiteral("Shared"));

    auto *dataView = harness.dataView.dataAccess()->findChild<QTreeView *>(QStringLiteral("dataView"));
    QVERIFY(dataView);
    dataView->selectAll();
    harness.coordinator->removeSelectionFromView();

    QVERIFY(!harness.dataView.dataAccess()->hasData());
    QVERIFY(harness.backend.unsubscribedNodeIds.isEmpty());
    QVERIFY(harness.dataAccess.isSubscribed(nodeId));
    QVERIFY(harness.dataAccess.isSubscribedFor(&harness.trendPanel, nodeId));

    auto *chart = harness.trendPanel.findChild<TrendGraphWidget *>();
    QVERIFY(chart);
    chart->removeNode(nodeId);
    QCOMPARE(harness.backend.unsubscribedNodeIds, QStringList{nodeId});
    QVERIFY(!harness.dataAccess.isSubscribed(nodeId));
}

///
/// \brief Subscribing a node from Trends does not assign a subscription to an unsubscribed Data Access row.
///
void TestDataAccessCoordinatorActions::subscribingTrendDoesNotMarkUnsubscribedDataAccessRow()
{
    CoordinatorHarness harness;
    harness.backend.setState(OpcUaConnectionState::Connected);
    const QString nodeId = QStringLiteral("ns=2;s=TrendOnly");
    harness.publishWritableVariable(nodeId);

    harness.coordinator->addSelectedToView();
    QCOMPARE(harness.dataView.dataAccess()->monitoredNodes().size(), 1);
    QVERIFY(harness.dataView.dataAccess()->monitoredNodes().first().subscriptionName.isEmpty());

    harness.trendPanel.addNode(nodeId, QStringLiteral("TrendOnly"));
    emit harness.backend.monitoringFinished(nodeId, true, true, QString());

    QVERIFY(harness.dataView.dataAccess()->monitoredNodes().first().subscriptionName.isEmpty());
}

///
/// \brief Disconnecting and clearing the runtime state resets the monitoring actions.
///
void TestDataAccessCoordinatorActions::clearRuntimeStateResetsMonitoring()
{
    CoordinatorHarness harness;
    harness.backend.setState(OpcUaConnectionState::Connected);
    const QString nodeId = QStringLiteral("ns=2;s=Demo");
    harness.publishWritableVariable(nodeId);
    harness.coordinator->subscribeSelected();
    emit harness.backend.monitoringFinished(nodeId, true, true, QString());

    harness.backend.setState(OpcUaConnectionState::Disconnected);
    harness.coordinator->clearRuntimeState();

    QVERIFY(!harness.actions.subscribe->isEnabled());
    QVERIFY(!harness.actions.unsubscribe->isEnabled());
    QVERIFY(!harness.actions.clearDataAccess->isEnabled());
}

///
/// \brief Going offline keeps the listed rows the user collected, unlike clearing (issue #7).
///
void TestDataAccessCoordinatorActions::offlineKeepsTheCollectedRows()
{
    CoordinatorHarness harness;
    harness.backend.setState(OpcUaConnectionState::Connected);
    const QString nodeId = QStringLiteral("ns=2;s=Demo");
    harness.publishWritableVariable(nodeId);
    harness.coordinator->addSelectedToView();
    QVERIFY(harness.dataView.dataAccess()->hasData());

    harness.backend.setState(OpcUaConnectionState::Disconnected);
    harness.coordinator->setOffline(true);

    QCOMPARE(harness.dataView.dataAccess()->monitoredNodes().size(), 1);
    QVERIFY(!harness.actions.subscribe->isEnabled());
    QVERIFY(!harness.actions.unsubscribe->isEnabled());

    harness.coordinator->clearRuntimeState();
    QVERIFY(!harness.dataView.dataAccess()->hasData());
}


///
/// \brief A corrected string NodeId retains embedded separators and starts monitoring.
///
void TestDataAccessCoordinatorActions::manualNodeWithoutSelection()
{
    CoordinatorHarness harness;
    harness.backend.setState(OpcUaConnectionState::Connected);
    auto *widget = harness.dataView.dataAccess();
    auto *button = widget->findChild<QToolButton *>(QStringLiteral("addNodeButton"));
    QVERIFY(button && button->menu());
    QCOMPARE(button->popupMode(), QToolButton::MenuButtonPopup);
    auto *action = widget->findChild<QAction *>(QStringLiteral("actionAddByNodeId"));
    QVERIFY(action && button->menu()->actions().contains(action));
    const QString id = QStringLiteral("ns=2;s=Line;Temperature");
    QTimer::singleShot(0, widget, [id] { enterNodeIds({QStringLiteral("invalid"), id}); });
    action->trigger();
    QCOMPARE(harness.backend.readNodeIds, QStringList{id});
    QVERIFY(!widget->hasData());

    OpcUaNodeDetails details;
    details.nodeId = id;
    details.nodeClass = OpcUa::Variable;
    emit harness.backend.nodeDetailsReady(details, QString());
    QVERIFY(widget->hasData());
    QCOMPARE(harness.backend.subscribedNodeIds, QStringList{id});
    QTimer::singleShot(0, widget, [id] { enterNodeIds({id}); });
    action->trigger();
    QCOMPARE(harness.backend.readNodeIds, QStringList{id});
    harness.coordinator->setOffline(true);
    QVERIFY(!action->isEnabled());
}

///
/// \brief Malformed identifiers and cancellation never issue a server read.
///
void TestDataAccessCoordinatorActions::invalidNodeIdThenCancel()
{
    CoordinatorHarness harness;
    harness.backend.setState(OpcUaConnectionState::Connected);
    QTimer::singleShot(0, this, [] {
        enterNodeIds({QString(), QStringLiteral("ns=65536;s=x"), QStringLiteral("i=4294967296"),
                      QStringLiteral("g=broken"), QStringLiteral("b=???")});
    });
    emit harness.dataView.dataAccess()->addByNodeIdRequested();
    QVERIFY(harness.backend.readNodeIds.isEmpty());
}

///
/// \brief Covers failed reads and successful reads of non-variable nodes.
///
void TestDataAccessCoordinatorActions::manualNodeRejected_data()
{
    QTest::addColumn<QString>("error");
    QTest::newRow("object") << QString();
    QTest::newRow("read failed") << QStringLiteral("Read timed out");
}

///
/// \brief A rejected manual entry cannot leave a pending subscription behind.
///
void TestDataAccessCoordinatorActions::manualNodeRejected()
{
    QFETCH(QString, error);
    CoordinatorHarness harness;
    harness.backend.setState(OpcUaConnectionState::Connected);
    QTimer::singleShot(0, this, [] { enterNodeIds({QStringLiteral("i=85")}); });
    emit harness.dataView.dataAccess()->addByNodeIdRequested();
    OpcUaNodeDetails details;
    details.nodeId = QStringLiteral("ns=0;i=85");
    QCOMPARE(harness.backend.readNodeIds, QStringList{details.nodeId});
    details.nodeClass = OpcUa::Object;
    answerNextDialog(DialogButtonBox::Ok);
    emit harness.backend.nodeDetailsReady(details, error);
    details.nodeClass = OpcUa::Variable;
    emit harness.backend.nodeDetailsReady(details, QString());
    QVERIFY(!harness.dataView.dataAccess()->hasData());
    QVERIFY(harness.backend.subscribedNodeIds.isEmpty());
}

int main(int argc, char *argv[])
{
    Application app(argc, argv);
    TestDataAccessCoordinatorActions test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_dataaccesscoordinator_actions.moc"
