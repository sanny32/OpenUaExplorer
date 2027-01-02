// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file test_features.cpp
/// \brief Tests the UI feature host, contributed docks, and selection context.
///

#include <QAction>
#include <QDockWidget>
#include <QMenu>
#include <QSettings>
#include <QSignalSpy>
#include <QTableView>
#include <QTemporaryDir>
#include <QTest>
#include <QTranslator>
#include <QTreeView>

#include "application.h"
#include "features/featurecommands.h"
#include "features/featuremanager.h"
#include "features/selectioncontext.h"
#include "mainwindow.h"
#include "opcua/opcuatypes.h"
#include "opcua/standardnodeid.h"
#include "settingsstore.h"
#include "widgets/addressspacewidget.h"

///
/// \brief Tests feature-hosted UI contributions.
///
class TestFeatures : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanup();

    void builtinFeaturesContributeExpectedDocks();
    void addressSpaceRootNameIsNotTranslated();
    void rootVisibilityUpdatesOpenTree();
    void signalTreeRequestRevealsLoadedNodeAndDock();
    void selectionContextPublishesOnlyCurrentDetails();
    void selectionContextRequestsHistoryOnlyForHistorizingNodes();
    void selectionContextRequestsEventMonitorOnlyForEventNotifiers();
    void selectionContextRequestsEventHistoryOnlyForHistoryReadNotifiers();

private:
    QTemporaryDir _settingsDirectory;
};

namespace {

///
/// \brief Supplies a translation that exposes accidental localization of the root label.
///
class RootTranslator : public QTranslator
{
public:
    ///
    /// \brief Translates only the address-space root label.
    /// \param context Translation context.
    /// \param sourceText Source text.
    /// \param disambiguation Optional disambiguation text.
    /// \param n Numerus value.
    /// \return Test translation for Root, or an empty string for other messages.
    ///
    QString translate(const char *context, const char *sourceText,
                      const char *disambiguation = nullptr, int n = -1) const override;
};

///
/// \brief Translates only the address-space root label.
/// \param context Translation context.
/// \param sourceText Source text.
/// \param disambiguation Optional disambiguation text.
/// \param n Numerus value.
/// \return Test translation for Root, or an empty string for other messages.
///
QString RootTranslator::translate(const char *context, const char *sourceText,
                                  const char *disambiguation, int n) const
{
    Q_UNUSED(disambiguation)
    Q_UNUSED(n)
    if (qstrcmp(context, "AddressSpaceFeature") == 0 && qstrcmp(sourceText, "Root") == 0)
        return QStringLiteral("Localized Root");
    return {};
}

} // namespace

///
/// \brief Routes settings to a temporary directory and registers spy metatypes.
///
void TestFeatures::initTestCase()
{
    QVERIFY(_settingsDirectory.isValid());
    QCoreApplication::setOrganizationName(QStringLiteral("OpenUaExplorerFeatureTests"));
    QCoreApplication::setApplicationName(QStringLiteral("OpenUaExplorerFeatureTests"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                       _settingsDirectory.path());

    qRegisterMetaType<OpcUaNodeInfo>("OpcUaNodeInfo");
    qRegisterMetaType<OpcUaNodeDetails>("OpcUaNodeDetails");
}

///
/// \brief Clears settings between tests.
///
void TestFeatures::cleanup()
{
    SettingsStore settings;
    settings.clear();
}

///
/// \brief Built-in features create the migrated docks and expose them through View.
///
void TestFeatures::builtinFeaturesContributeExpectedDocks()
{
    MainWindow window;

    const QStringList dockNames = {
        QStringLiteral("addressSpaceDock"),
        QStringLiteral("nodeDetailsDock"),
        QStringLiteral("attributesDock"),
        QStringLiteral("logDock"),
    };
    QMenu *viewMenu = window.findChild<QMenu *>(QStringLiteral("menuView"));
    QVERIFY(viewMenu);

    for (const QString &dockName : dockNames) {
        QDockWidget *dock = window.findChild<QDockWidget *>(dockName);
        QVERIFY2(dock, qPrintable(dockName));
        QVERIFY(dock->widget());
        QVERIFY(viewMenu->actions().contains(dock->toggleViewAction()));
    }

    QDockWidget *nodeDetailsDock =
        window.findChild<QDockWidget *>(QStringLiteral("nodeDetailsDock"));
    QVERIFY(nodeDetailsDock->widget()->findChild<QTableView *>(QStringLiteral("nodeInfoTable")));
    QVERIFY(nodeDetailsDock->widget()->findChild<QTableView *>(QStringLiteral("referencesTable")));
}

///
/// \brief The standard Root label remains protocol terminology in every UI language.
///
void TestFeatures::addressSpaceRootNameIsNotTranslated()
{
    RootTranslator translator;
    QCoreApplication::installTranslator(&translator);

    MainWindow window;
    auto *features = window.findChild<FeatureManager *>();
    auto *tree = window.findChild<QTreeView *>(QStringLiteral("addressTree"));
    QVERIFY(features);
    QVERIFY(tree);
    QVERIFY(features->triggerCommand(FeatureCommandIds::addressSpaceBrowse()));

    const QString rootName = tree->model()->data(tree->model()->index(0, 0)).toString();
    QCoreApplication::removeTranslator(&translator);

    QCOMPARE(rootName, QStringLiteral("Root"));
}

///
/// \brief The application preference reaches both open and newly created trees.
///
void TestFeatures::rootVisibilityUpdatesOpenTree()
{
    MainWindow window;
    auto *features = window.findChild<FeatureManager *>();
    auto *tree = window.findChild<QTreeView *>(QStringLiteral("addressTree"));
    QVERIFY(features);
    QVERIFY(tree);
    QVERIFY(features->triggerCommand(FeatureCommandIds::addressSpaceBrowse()));
    const auto root = tree->model()->index(0, 0);
    QVERIFY(root.isValid());
    QCOMPARE(tree->rootIndex(), root);

    theApp()->setShowRoot(true);
    QVERIFY(!tree->rootIndex().isValid());
    AddressSpaceWidget second;
    OpcUaNodeInfo info;
    info.nodeId = QString::fromLatin1(StandardNodeId::ObjectsFolder);
    second.setRootNode(info);
    QCOMPARE(second.selectedNode().nodeId, info.nodeId);

    theApp()->setShowRoot(false);
    QCOMPARE(tree->rootIndex(), root);
}

///
/// \brief A signal-tree request opens its dock and selects an already browsed node.
///
void TestFeatures::signalTreeRequestRevealsLoadedNodeAndDock()
{
    MainWindow window;
    auto *features = window.findChild<FeatureManager *>();
    auto *selection = window.findChild<SelectionContext *>();
    auto *addressSpace = window.findChild<AddressSpaceWidget *>();
    auto *tree = window.findChild<QTreeView *>(QStringLiteral("addressTree"));
    auto *dock = window.findChild<QDockWidget *>(QStringLiteral("addressSpaceDock"));
    QVERIFY(features);
    QVERIFY(selection);
    QVERIFY(addressSpace);
    QVERIFY(tree);
    QVERIFY(dock);
    QVERIFY(features->triggerCommand(FeatureCommandIds::addressSpaceBrowse()));

    OpcUaNodeInfo folder;
    folder.nodeId = QStringLiteral("ns=2;s=Machine");
    folder.displayName = QStringLiteral("Machine");
    folder.nodeClass = OpcUa::Object;
    folder.hasChildren = true;
    addressSpace->setBrowseChildren(QString::fromLatin1(StandardNodeId::ObjectsFolder),
                                    {folder}, QString());

    OpcUaNodeInfo node;
    node.nodeId = QStringLiteral("ns=2;s=Temperature");
    node.displayName = QStringLiteral("Temperature");
    node.nodeClass = OpcUa::Variable;
    node.hasChildren = false;
    addressSpace->setBrowseChildren(folder.nodeId, {node}, QString());
    const QModelIndex rootIndex = tree->model()->index(0, 0);
    const QModelIndex folderIndex = tree->model()->index(0, 0, rootIndex);
    tree->collapse(folderIndex);
    dock->hide();
    QVERIFY(dock->isHidden());

    selection->requestShowInAddressSpace(node.nodeId);

    QCOMPARE(addressSpace->selectedNode().nodeId, node.nodeId);
    QVERIFY(tree->isExpanded(folderIndex));
    QVERIFY(!dock->isHidden());
}

///
/// \brief SelectionContext ignores stale details from previously selected nodes.
///
void TestFeatures::selectionContextPublishesOnlyCurrentDetails()
{
    SelectionContext selection;
    QSignalSpy selectedSpy(&selection, &SelectionContext::nodeSelected);
    QSignalSpy detailsSpy(&selection, &SelectionContext::detailsReady);
    QSignalSpy clearedSpy(&selection, &SelectionContext::cleared);
    QVERIFY(selectedSpy.isValid());
    QVERIFY(detailsSpy.isValid());
    QVERIFY(clearedSpy.isValid());

    OpcUaNodeInfo firstNode;
    firstNode.nodeId = QStringLiteral("ns=2;s=First");
    OpcUaNodeInfo secondNode;
    secondNode.nodeId = QStringLiteral("ns=2;s=Second");
    OpcUaNodeDetails firstDetails;
    firstDetails.nodeId = firstNode.nodeId;
    OpcUaNodeDetails secondDetails;
    secondDetails.nodeId = secondNode.nodeId;

    selection.selectNode(firstNode);
    selection.setDetails(firstDetails, QString());
    QCOMPARE(selectedSpy.count(), 1);
    QCOMPARE(detailsSpy.count(), 1);
    QCOMPARE(selection.currentDetails().nodeId, firstNode.nodeId);

    selection.selectNode(secondNode);
    selection.setDetails(firstDetails, QString());
    QCOMPARE(selectedSpy.count(), 2);
    QCOMPARE(detailsSpy.count(), 1);

    selection.setDetails(secondDetails, QString());
    QCOMPARE(detailsSpy.count(), 2);
    QCOMPARE(selection.currentDetails().nodeId, secondNode.nodeId);

    selection.clear();
    QCOMPARE(clearedSpy.count(), 1);
    QVERIFY(selection.currentNode().nodeId.isEmpty());
    QVERIFY(selection.currentDetails().nodeId.isEmpty());
}

///
/// \brief SelectionContext waits for details and requests history only for historizing variables.
///
void TestFeatures::selectionContextRequestsHistoryOnlyForHistorizingNodes()
{
    SelectionContext selection;
    QSignalSpy selectedSpy(&selection, &SelectionContext::nodeSelected);
    QSignalSpy historySpy(&selection, &SelectionContext::historyReadRequested);
    QVERIFY(selectedSpy.isValid());
    QVERIFY(historySpy.isValid());

    OpcUaNodeInfo node;
    node.nodeId = QStringLiteral("ns=2;s=Trend");
    node.nodeClass = OpcUa::Variable;
    node.displayName = QStringLiteral("Trend");

    selection.requestHistory(node);
    QCOMPARE(selectedSpy.count(), 1);
    QCOMPARE(historySpy.count(), 0);

    OpcUaNodeDetails details;
    details.nodeId = node.nodeId;
    details.nodeClass = OpcUa::Variable;
    selection.setDetails(details, QString());
    QCOMPARE(historySpy.count(), 0);

    selection.requestHistory(node);
    details.historizing = true;
    selection.setDetails(details, QString());
    QCOMPARE(historySpy.count(), 1);
    QCOMPARE(historySpy.first().first().value<OpcUaNodeInfo>().nodeId, node.nodeId);
}

///
/// \brief SelectionContext waits for details and requests events only for event notifiers.
///
void TestFeatures::selectionContextRequestsEventMonitorOnlyForEventNotifiers()
{
    SelectionContext selection;
    QSignalSpy eventSpy(&selection, &SelectionContext::eventMonitorRequested);
    QVERIFY(eventSpy.isValid());

    OpcUaNodeInfo node;
    node.nodeId = QStringLiteral("ns=0;i=2253");
    node.nodeClass = OpcUa::Object;
    node.displayName = QStringLiteral("Server");

    selection.requestEventMonitor(node);
    QCOMPARE(eventSpy.count(), 0);

    OpcUaNodeDetails details;
    details.nodeId = node.nodeId;
    details.nodeClass = OpcUa::Object;
    selection.setDetails(details, QString());
    QCOMPARE(eventSpy.count(), 0);

    selection.requestEventMonitor(node);
    details.eventNotifier = OpcUa::SubscribeToEvents;
    selection.setDetails(details, QString());
    QCOMPARE(eventSpy.count(), 1);
    QCOMPARE(eventSpy.first().first().value<OpcUaNodeInfo>().nodeId, node.nodeId);
}

///
/// \brief SelectionContext waits for details and requests event history only for HistoryRead notifiers.
///
void TestFeatures::selectionContextRequestsEventHistoryOnlyForHistoryReadNotifiers()
{
    SelectionContext selection;
    QSignalSpy eventHistorySpy(&selection, &SelectionContext::eventsHistoryReadRequested);
    QVERIFY(eventHistorySpy.isValid());

    OpcUaNodeInfo node;
    node.nodeId = QStringLiteral("ns=0;i=2253");
    node.nodeClass = OpcUa::Object;
    node.displayName = QStringLiteral("Server");

    selection.requestEventsHistory(node);
    QCOMPARE(eventHistorySpy.count(), 0);

    OpcUaNodeDetails details;
    details.nodeId = node.nodeId;
    details.nodeClass = OpcUa::Object;
    selection.setDetails(details, QString());
    QCOMPARE(eventHistorySpy.count(), 0);

    selection.requestEventsHistory(node);
    details.eventNotifier = OpcUa::HistoryRead;
    selection.setDetails(details, QString());
    QCOMPARE(eventHistorySpy.count(), 1);
    QCOMPARE(eventHistorySpy.first().first().value<OpcUaNodeInfo>().nodeId, node.nodeId);
}

///
/// \brief Runs the suite under the application class used by the main window.
/// \param argc Argument count.
/// \param argv Argument vector.
/// \return Test exit code.
///
int main(int argc, char *argv[])
{
    Application app(argc, argv);
    TestFeatures test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_features.moc"
