// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file test_addressspacewidget.cpp
/// \brief Tests AddressSpaceWidget selection-dependent detail views.
///

#include <QAbstractItemModel>
#include <QBuffer>
#include <QColor>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QEvent>
#include <QIcon>
#include <QImage>
#include <QLineEdit>
#include <QProgressBar>
#include <QSignalSpy>
#include <QTableView>
#include <QTest>
#include <QTranslator>
#include <QTreeView>

#include "dialogs/nodesetexportdialog.h"
#include "opcua/standardnodeid.h"
#include "widgets/addressspacewidget.h"
#include "widgets/spinneraction.h"
#include "widgets/elidedlabel.h"

///
/// \brief UI tests for AddressSpaceWidget.
///
class TestAddressSpaceWidget : public QObject
{
    Q_OBJECT

private slots:
    void exportScopeAndDefaults();
    void exportPathBelowCounter();
    void rootVisibilityPreservesNavigation();
    void selectionRefreshesReferences();
    void searchRequestsSubtreeCrawl();
    void searchSpinnerReplacesClearButton();
    void searchSpinnerRotatesWhileSearching();
    void searchRevealsMatchAsBrowseResultsArrive();
    void searchReportsMissingNode();
    void repeatedReturnContinuesTheSameSearch();
    void editingThePatternCancelsTheSearch();
    void exhaustedSearchReportsNoMoreMatches();
    void offlineKeepsTheBrowsedTreeAndStopsRequests();
    void reconnectRestoresTheHeldExpansion();
    void restoreBrowsesSiblingBranchesOneAtATime();
    void restoreContinuesPastAFailedBranch();
    void languageChangeRelabelsTheNodeInfoRows();
    void serverIconsReplaceNodeClassIcons();
    void selectedServerIconsStayLegible();
};

namespace {

///
/// \brief Builds an OPC UA node info item for widget tests.
/// \param nodeId NodeId string.
/// \param displayName DisplayName text.
/// \param referenceTypeId Reference type NodeId.
/// \param hasChildren Whether the node may have children.
/// \return Node info item.
///
OpcUaNodeInfo makeNode(const QString &nodeId, const QString &displayName,
                       const QString &referenceTypeId = QString(), bool hasChildren = false)
{
    OpcUaNodeInfo node;
    node.nodeId = nodeId;
    node.browseName = displayName;
    node.displayName = displayName;
    node.referenceTypeId = referenceTypeId;
    node.nodeClass = hasChildren ? 1 : 2;
    node.hasChildren = hasChildren;
    return node;
}

///
/// \brief Encodes an image as PNG, as a server stores it in an Icon property.
/// \param image Image to encode.
/// \return PNG data.
///
QByteArray pngData(const QImage &image)
{
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return data;
}

///
/// \brief Encodes a 32x32 PNG with a centred square of one colour on a transparent ground.
/// \param color Colour of the square.
/// \return PNG data.
///
QByteArray squarePng(const QColor &color)
{
    QImage image(32, 32, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    for (int y = 8; y < 24; ++y) {
        for (int x = 8; x < 24; ++x)
            image.setPixelColor(x, y, color);
    }
    return pngData(image);
}

///
/// \brief Reports whether an icon renders any non-transparent pixel.
/// \param icon Icon to inspect.
/// \param size Pixmap size to render.
/// \return True when at least one pixel is drawn.
///
bool hasVisiblePixels(const QIcon &icon, int size)
{
    const QImage frame = icon.pixmap(size, size).toImage();
    for (int y = 0; y < frame.height(); ++y) {
        for (int x = 0; x < frame.width(); ++x) {
            if (qAlpha(frame.pixel(x, y)) > 0)
                return true;
        }
    }
    return false;
}

///
/// \brief Reports whether every drawn pixel of an icon has lost its colour.
/// \param icon Icon to inspect.
/// \return True when no drawn pixel carries saturation.
///
bool isGreyscale(const QIcon &icon)
{
    const QImage frame = icon.pixmap(16, 16).toImage();
    for (int y = 0; y < frame.height(); ++y) {
        for (int x = 0; x < frame.width(); ++x) {
            const QColor pixel = frame.pixelColor(x, y);
            if (pixel.alpha() > 0 && pixel.saturation() > 0)
                return false;
        }
    }
    return true;
}

///
/// \brief Supplies a translation for the node-info label column.
///
class NodeInfoTranslator : public QTranslator
{
public:
    ///
    /// \brief Translates only the node-info NodeId label.
    /// \param context Translation context.
    /// \param sourceText Source text.
    /// \param disambiguation Optional disambiguation text.
    /// \param n Numerus value.
    /// \return Test translation for Node Id, or an empty string for other messages.
    ///
    QString translate(const char *context, const char *sourceText,
                      const char *disambiguation = nullptr, int n = -1) const override;
};

///
/// \brief Translates only the node-info NodeId label.
/// \param context Translation context.
/// \param sourceText Source text.
/// \param disambiguation Optional disambiguation text.
/// \param n Numerus value.
/// \return Test translation for Node Id, or an empty string for other messages.
///
QString NodeInfoTranslator::translate(const char *context, const char *sourceText,
                                      const char *disambiguation, int n) const
{
    Q_UNUSED(disambiguation)
    Q_UNUSED(n)
    if (qstrcmp(context, "AddressSpaceWidget") == 0 && qstrcmp(sourceText, "Node Id") == 0)
        return QStringLiteral("Localized Node Id");
    return {};
}

} // namespace

///
/// \brief Toggling Root preserves loaded branches and keeps selection on a visible row.
///
void TestAddressSpaceWidget::rootVisibilityPreservesNavigation()
{
    AddressSpaceWidget widget;
    auto *tree = widget.findChild<QTreeView *>(QStringLiteral("addressTree"));
    QVERIFY(tree);
    const auto root = makeNode(QStringLiteral("ns=0;i=84"), QStringLiteral("Root"), {}, true);
    const auto objects = makeNode(QStringLiteral("ns=0;i=85"), QStringLiteral("Objects"), {}, true);
    const auto level = makeNode(QStringLiteral("ns=2;s=Level"), QStringLiteral("Level"));
    QSignalSpy browse(&widget, &AddressSpaceWidget::browseRequested);
    widget.setRootNode(root);
    const QModelIndex rootIndex = tree->model()->index(0, 0);
    QCOMPARE(tree->rootIndex(), rootIndex);
    QCOMPARE(browse.size(), 1);
    widget.restoreExpansion({root.nodeId}, root.nodeId);
    widget.setBrowseChildren(root.nodeId, {objects}, {});
    QCOMPARE(widget.selectedNode().nodeId, objects.nodeId);

    widget.setRootVisible(true);
    QVERIFY(!tree->rootIndex().isValid());
    QVERIFY(tree->isExpanded(rootIndex));
    tree->setCurrentIndex(rootIndex);
    widget.setRootVisible(false);
    QCOMPARE(widget.selectedNode().nodeId, objects.nodeId);
    widget.restoreExpansion({root.nodeId, objects.nodeId}, level.nodeId);
    QCOMPARE(browse.size(), 2);
    QCOMPARE(browse.last().first().toString(), objects.nodeId);
    widget.setBrowseChildren(objects.nodeId, {level}, {});
    QCOMPARE(widget.selectedNode().nodeId, level.nodeId);
    const auto expanded = widget.expandedNodeIds();
    widget.setRootVisible(true);
    widget.setRootVisible(false);
    QCOMPARE(widget.expandedNodeIds(), expanded);
    QCOMPARE(widget.selectedNode().nodeId, level.nodeId);
    QCOMPARE(browse.size(), 2);
}

///
/// \brief Selecting another node replaces the references table instead of leaving stale rows.
///
void TestAddressSpaceWidget::selectionRefreshesReferences()
{
    AddressSpaceWidget widget;
    widget.setRootVisible(true);
    auto *tree = widget.findChild<QTreeView *>(QStringLiteral("addressTree"));
    auto *references = widget.findChild<QTableView *>(QStringLiteral("referencesTable"));
    QVERIFY(tree);
    QVERIFY(references);
    QSignalSpy referencesSpy(&widget, &AddressSpaceWidget::referencesRequested);

    const OpcUaNodeInfo root = makeNode(QStringLiteral("ns=0;i=84"),
                                        QStringLiteral("Root"), QString(), true);
    const OpcUaNodeInfo device = makeNode(QStringLiteral("ns=2;s=Device"),
                                          QStringLiteral("Device"),
                                          QStringLiteral("ns=0;i=35"), true);
    const OpcUaNodeInfo levelViaOrganizes = makeNode(QStringLiteral("ns=2;s=Level"),
                                                     QStringLiteral("Level"),
                                                     QStringLiteral("ns=0;i=35"));
    const OpcUaNodeInfo levelViaHasComponent = makeNode(QStringLiteral("ns=2;s=Level"),
                                                        QStringLiteral("Level"),
                                                        QStringLiteral("ns=0;i=47"));

    widget.setRootNode(root);
    widget.setBrowseChildren(root.nodeId, {device}, QString());
    widget.setBrowseReferences(root.nodeId, {device, levelViaOrganizes,
                                             levelViaHasComponent}, QString());

    QCOMPARE(references->model()->rowCount(), 3);
    QCOMPARE(references->model()->data(references->model()->index(2, 0)).toString(),
             QStringLiteral("HasComponent"));

    const QModelIndex rootIndex = tree->model()->index(0, 0);
    const QModelIndex deviceIndex = tree->model()->index(0, 0, rootIndex);
    QVERIFY(deviceIndex.isValid());

    const int requestsBeforeDeviceSelection = referencesSpy.size();
    tree->setCurrentIndex(deviceIndex);
    QCOMPARE(referencesSpy.size(), requestsBeforeDeviceSelection + 1);
    QCOMPARE(referencesSpy.last().first().toString(), device.nodeId);
    QCOMPARE(references->model()->rowCount(), 0);

    const OpcUaNodeInfo alarm = makeNode(QStringLiteral("ns=2;s=Alarm"),
                                         QStringLiteral("Alarm"),
                                         QStringLiteral("ns=0;i=47"));
    widget.setBrowseChildren(device.nodeId, {alarm}, QString());
    widget.setBrowseReferences(device.nodeId, {alarm}, QString());
    QCOMPARE(references->model()->rowCount(), 1);
    QCOMPARE(references->model()->data(references->model()->index(0, 1)).toString(),
             alarm.displayName);

    const QModelIndex alarmIndex = tree->model()->index(0, 0, deviceIndex);
    QVERIFY(alarmIndex.isValid());
    tree->setCurrentIndex(alarmIndex);
    QCOMPARE(references->model()->rowCount(), 0);

    tree->setCurrentIndex(rootIndex);
    QCOMPARE(references->model()->rowCount(), 3);
}

///
/// \brief Pressing Return in the search box crawls the root's subtree and spins the indicator.
///
void TestAddressSpaceWidget::searchRequestsSubtreeCrawl()
{
    AddressSpaceWidget widget;
    auto *searchEdit = widget.findChild<QLineEdit *>(QStringLiteral("searchEdit"));
    auto *spinner = widget.findChild<SpinnerAction *>();
    QVERIFY(searchEdit);
    QVERIFY(spinner);
    QVERIFY(!spinner->isSpinning());
    QSignalSpy searchSpy(&widget, &AddressSpaceWidget::searchRequested);

    const OpcUaNodeInfo root = makeNode(QStringLiteral("ns=0;i=84"),
                                        QStringLiteral("Root"), QString(), true);
    widget.setRootNode(root);

    searchEdit->setText(QStringLiteral("  level  "));
    QTest::keyClick(searchEdit, Qt::Key_Return);

    QCOMPARE(searchSpy.size(), 1);
    QCOMPARE(searchSpy.last().at(0).toString(), root.nodeId);
    QCOMPARE(searchSpy.last().at(1).toString(), QStringLiteral("level"));
    QVERIFY(spinner->isSpinning());
    QVERIFY(spinner->isVisible());
    QVERIFY(hasVisiblePixels(spinner->icon(), spinner->spinnerSize()));
    QVERIFY(!searchEdit->isClearButtonEnabled());
}

///
/// \brief The busy spinner and the clear button never share the trailing icon slot.
///
void TestAddressSpaceWidget::searchSpinnerReplacesClearButton()
{
    AddressSpaceWidget widget;
    auto *searchEdit = widget.findChild<QLineEdit *>(QStringLiteral("searchEdit"));
    auto *spinner = widget.findChild<SpinnerAction *>();
    QVERIFY(searchEdit);
    QVERIFY(spinner);

    QVERIFY(searchEdit->isClearButtonEnabled());
    QVERIFY(!spinner->isVisible());

    widget.setRootNode(makeNode(QStringLiteral("ns=0;i=84"),
                                QStringLiteral("Root"), QString(), true));
    searchEdit->setText(QStringLiteral("level"));
    QTest::keyClick(searchEdit, Qt::Key_Return);

    QVERIFY(spinner->isVisible());
    QVERIFY(!searchEdit->isClearButtonEnabled());

    widget.setSearchResult({}, QString(), QString());

    QVERIFY(!spinner->isVisible());
    QVERIFY(searchEdit->isClearButtonEnabled());
}

///
/// \brief The spinner redraws itself at a new angle while the search runs.
///
void TestAddressSpaceWidget::searchSpinnerRotatesWhileSearching()
{
    AddressSpaceWidget widget;
    auto *searchEdit = widget.findChild<QLineEdit *>(QStringLiteral("searchEdit"));
    auto *spinner = widget.findChild<SpinnerAction *>();
    QVERIFY(searchEdit);
    QVERIFY(spinner);

    widget.setRootNode(makeNode(QStringLiteral("ns=0;i=84"),
                                QStringLiteral("Root"), QString(), true));
    searchEdit->setText(QStringLiteral("level"));
    QTest::keyClick(searchEdit, Qt::Key_Return);
    QVERIFY(spinner->isSpinning());

    const int size = spinner->spinnerSize();
    const QImage firstFrame = spinner->icon().pixmap(size, size).toImage();
    QVERIFY(!firstFrame.isNull());
    QTRY_VERIFY(spinner->icon().pixmap(size, size).toImage() != firstFrame);

    widget.setSearchResult({}, QString(), QString());
    QVERIFY(!spinner->isSpinning());
    QVERIFY(spinner->icon().isNull());
    QVERIFY(!spinner->isVisible());
}

///
/// \brief A search match is expanded to and selected once its ancestors' children load.
///
void TestAddressSpaceWidget::searchRevealsMatchAsBrowseResultsArrive()
{
    AddressSpaceWidget widget;
    auto *tree = widget.findChild<QTreeView *>(QStringLiteral("addressTree"));
    auto *searchEdit = widget.findChild<QLineEdit *>(QStringLiteral("searchEdit"));
    QVERIFY(tree);
    QVERIFY(searchEdit);

    const OpcUaNodeInfo root = makeNode(QStringLiteral("ns=0;i=84"),
                                        QStringLiteral("Root"), QString(), true);
    const OpcUaNodeInfo device = makeNode(QStringLiteral("ns=2;s=Device"),
                                          QStringLiteral("Device"),
                                          QStringLiteral("ns=0;i=35"), true);
    const OpcUaNodeInfo level = makeNode(QStringLiteral("ns=2;s=Level"),
                                         QStringLiteral("LevelIndicator"),
                                         QStringLiteral("ns=0;i=47"));

    widget.setRootNode(root);
    searchEdit->setText(QStringLiteral("level"));
    QTest::keyClick(searchEdit, Qt::Key_Return);

    auto *spinner = widget.findChild<SpinnerAction *>();
    QVERIFY(spinner);
    QVERIFY(spinner->isSpinning());

    widget.setSearchResult({root.nodeId, device.nodeId}, level.nodeId, QString());
    QVERIFY(!spinner->isSpinning());

    widget.setBrowseChildren(root.nodeId, {device}, QString());
    QVERIFY(tree->isExpanded(tree->model()->index(0, 0)));
    QVERIFY(widget.selectedNode().nodeId != level.nodeId);

    widget.setBrowseChildren(device.nodeId, {level}, QString());

    QCOMPARE(widget.selectedNode().nodeId, level.nodeId);
}

///
/// \brief A search that matches nothing reports it instead of touching the tree selection.
///
void TestAddressSpaceWidget::searchReportsMissingNode()
{
    AddressSpaceWidget widget;
    widget.setRootVisible(true);
    auto *searchEdit = widget.findChild<QLineEdit *>(QStringLiteral("searchEdit"));
    auto *spinner = widget.findChild<SpinnerAction *>();
    QVERIFY(searchEdit);
    QVERIFY(spinner);

    const OpcUaNodeInfo root = makeNode(QStringLiteral("ns=0;i=84"),
                                        QStringLiteral("Root"), QString(), true);
    widget.setRootNode(root);

    searchEdit->setText(QStringLiteral("missing"));
    QTest::keyClick(searchEdit, Qt::Key_Return);
    widget.setSearchResult({}, QString(), QString());

    QVERIFY(!spinner->isSpinning());
    QVERIFY(!spinner->isVisible());
    QVERIFY(searchEdit->toolTip().contains(QStringLiteral("missing")));
    QCOMPARE(widget.selectedNode().nodeId, root.nodeId);
}

///
/// \brief Pressing Return after a match re-issues the same request so the crawl continues.
///
void TestAddressSpaceWidget::repeatedReturnContinuesTheSameSearch()
{
    AddressSpaceWidget widget;
    auto *searchEdit = widget.findChild<QLineEdit *>(QStringLiteral("searchEdit"));
    QVERIFY(searchEdit);
    QSignalSpy searchSpy(&widget, &AddressSpaceWidget::searchRequested);
    QSignalSpy cancelSpy(&widget, &AddressSpaceWidget::searchCancelRequested);

    const OpcUaNodeInfo root = makeNode(QStringLiteral("ns=0;i=84"),
                                        QStringLiteral("Root"), QString(), true);
    widget.setRootNode(root);

    searchEdit->setText(QStringLiteral("level"));
    QTest::keyClick(searchEdit, Qt::Key_Return);
    widget.setSearchResult({root.nodeId}, QStringLiteral("ns=2;s=First"), QString());

    QTest::keyClick(searchEdit, Qt::Key_Return);

    QCOMPARE(searchSpy.size(), 2);
    QCOMPARE(searchSpy.last().at(0).toString(), root.nodeId);
    QCOMPARE(searchSpy.last().at(1).toString(), QStringLiteral("level"));
    QCOMPARE(cancelSpy.size(), 0);
}

///
/// \brief Changing the pattern drops the paused crawl instead of continuing it.
///
void TestAddressSpaceWidget::editingThePatternCancelsTheSearch()
{
    AddressSpaceWidget widget;
    auto *searchEdit = widget.findChild<QLineEdit *>(QStringLiteral("searchEdit"));
    QVERIFY(searchEdit);
    QSignalSpy cancelSpy(&widget, &AddressSpaceWidget::searchCancelRequested);

    const OpcUaNodeInfo root = makeNode(QStringLiteral("ns=0;i=84"),
                                        QStringLiteral("Root"), QString(), true);
    widget.setRootNode(root);

    searchEdit->setText(QStringLiteral("level"));
    QTest::keyClick(searchEdit, Qt::Key_Return);
    widget.setSearchResult({root.nodeId}, QStringLiteral("ns=2;s=First"), QString());
    QCOMPARE(cancelSpy.size(), 0);

    searchEdit->setText(QStringLiteral("levels"));

    QCOMPARE(cancelSpy.size(), 1);
}

///
/// \brief Running out of matches is reported differently from never finding one.
///
void TestAddressSpaceWidget::exhaustedSearchReportsNoMoreMatches()
{
    AddressSpaceWidget widget;
    auto *searchEdit = widget.findChild<QLineEdit *>(QStringLiteral("searchEdit"));
    QVERIFY(searchEdit);

    const OpcUaNodeInfo root = makeNode(QStringLiteral("ns=0;i=84"),
                                        QStringLiteral("Root"), QString(), true);
    widget.setRootNode(root);

    searchEdit->setText(QStringLiteral("level"));
    QTest::keyClick(searchEdit, Qt::Key_Return);
    widget.setSearchResult({root.nodeId}, QStringLiteral("ns=2;s=First"), QString());

    QTest::keyClick(searchEdit, Qt::Key_Return);
    widget.setSearchResult({}, QString(), QString());

    QVERIFY(searchEdit->toolTip().contains(QStringLiteral("No more nodes")));
}

///
/// \brief Losing the connection keeps the browsed tree instead of emptying it (issue #7).
///
void TestAddressSpaceWidget::offlineKeepsTheBrowsedTreeAndStopsRequests()
{
    AddressSpaceWidget widget;
    auto *tree = widget.findChild<QTreeView *>(QStringLiteral("addressTree"));
    auto *searchEdit = widget.findChild<QLineEdit *>(QStringLiteral("searchEdit"));
    QVERIFY(tree);
    QVERIFY(searchEdit);

    const OpcUaNodeInfo root = makeNode(QStringLiteral("ns=0;i=84"),
                                        QStringLiteral("Root"), QString(), true);
    const OpcUaNodeInfo device = makeNode(QStringLiteral("ns=2;s=Device"),
                                          QStringLiteral("Device"),
                                          QStringLiteral("ns=0;i=35"), true);
    const OpcUaNodeInfo level = makeNode(QStringLiteral("ns=2;s=Level"),
                                         QStringLiteral("Level"),
                                         QStringLiteral("ns=0;i=47"));

    widget.setRootNode(root);
    widget.setBrowseChildren(root.nodeId, {device}, QString());
    widget.setBrowseChildren(device.nodeId, {level}, QString());

    const QModelIndex rootIndex = tree->model()->index(0, 0);
    const QModelIndex deviceIndex = tree->model()->index(0, 0, rootIndex);
    tree->expand(deviceIndex);
    QCOMPARE(widget.expandedNodeIds(), QStringList({root.nodeId, device.nodeId}));

    QSignalSpy browseSpy(&widget, &AddressSpaceWidget::browseRequested);
    QSignalSpy referencesSpy(&widget, &AddressSpaceWidget::referencesRequested);
    QSignalSpy selectionSpy(&widget, &AddressSpaceWidget::nodeSelected);
    widget.setOffline(true);

    QCOMPARE(tree->model()->rowCount(), 1);
    QCOMPARE(tree->model()->rowCount(rootIndex), 1);
    QCOMPARE(widget.expandedNodeIds(), QStringList({root.nodeId, device.nodeId}));
    QVERIFY(!searchEdit->isEnabled());
    QVERIFY(isGreyscale(tree->model()->data(deviceIndex, Qt::DecorationRole).value<QIcon>()));

    tree->setCurrentIndex(tree->model()->index(0, 0, deviceIndex));
    QCOMPARE(referencesSpy.size(), 0);
    QCOMPARE(selectionSpy.size(), 0);
    QCOMPARE(browseSpy.size(), 0);

    widget.setOffline(false);
    QVERIFY(searchEdit->isEnabled());
    QVERIFY(!isGreyscale(tree->model()->data(deviceIndex, Qt::DecorationRole).value<QIcon>()));
    tree->setCurrentIndex(deviceIndex);
    QCOMPARE(referencesSpy.size(), 1);
    QCOMPARE(selectionSpy.size(), 1);
}

///
/// \brief Reconnecting re-expands the tree from the held navigation state (issue #7).
///
void TestAddressSpaceWidget::reconnectRestoresTheHeldExpansion()
{
    AddressSpaceWidget widget;
    auto *tree = widget.findChild<QTreeView *>(QStringLiteral("addressTree"));
    QVERIFY(tree);

    const OpcUaNodeInfo root = makeNode(QStringLiteral("ns=0;i=84"),
                                        QStringLiteral("Root"), QString(), true);
    const OpcUaNodeInfo device = makeNode(QStringLiteral("ns=2;s=Device"),
                                          QStringLiteral("Device"),
                                          QStringLiteral("ns=0;i=35"), true);
    const OpcUaNodeInfo level = makeNode(QStringLiteral("ns=2;s=Level"),
                                         QStringLiteral("Level"),
                                         QStringLiteral("ns=0;i=47"));

    widget.setRootNode(root);
    widget.setBrowseChildren(root.nodeId, {device}, QString());
    widget.setBrowseChildren(device.nodeId, {level}, QString());
    const QModelIndex rootIndex = tree->model()->index(0, 0);
    const QModelIndex deviceIndex = tree->model()->index(0, 0, rootIndex);
    tree->expand(deviceIndex);
    tree->setCurrentIndex(tree->model()->index(0, 0, deviceIndex));

    const QStringList held = widget.expandedNodeIds();
    const QString selected = widget.selectedNode().nodeId;
    QCOMPARE(selected, level.nodeId);

    widget.setOffline(true);
    widget.setOffline(false);
    widget.setRootNode(root);
    widget.restoreExpansion(held, selected);
    QCOMPARE(tree->model()->rowCount(tree->model()->index(0, 0)), 0);

    widget.setBrowseChildren(root.nodeId, {device}, QString());
    widget.setBrowseChildren(device.nodeId, {level}, QString());

    QCOMPARE(widget.expandedNodeIds(), held);
    QCOMPARE(widget.selectedNode().nodeId, selected);
}

///
/// \brief Restoring two expanded sibling branches browses them one after another.
///
/// Two browses in flight at once cancel each other, so the second branch may only be
/// requested once the first one has reported back.
///
void TestAddressSpaceWidget::restoreBrowsesSiblingBranchesOneAtATime()
{
    AddressSpaceWidget widget;
    auto *tree = widget.findChild<QTreeView *>(QStringLiteral("addressTree"));
    QVERIFY(tree);

    const OpcUaNodeInfo root = makeNode(QStringLiteral("ns=0;i=84"),
                                        QStringLiteral("Root"), QString(), true);
    const OpcUaNodeInfo alpha = makeNode(QStringLiteral("ns=2;s=Alpha"),
                                         QStringLiteral("Alpha"),
                                         QStringLiteral("ns=0;i=35"), true);
    const OpcUaNodeInfo beta = makeNode(QStringLiteral("ns=2;s=Beta"),
                                        QStringLiteral("Beta"),
                                        QStringLiteral("ns=0;i=35"), true);
    const OpcUaNodeInfo alphaLeaf = makeNode(QStringLiteral("ns=2;s=AlphaLeaf"),
                                             QStringLiteral("AlphaLeaf"),
                                             QStringLiteral("ns=0;i=47"));
    const OpcUaNodeInfo betaLeaf = makeNode(QStringLiteral("ns=2;s=BetaLeaf"),
                                            QStringLiteral("BetaLeaf"),
                                            QStringLiteral("ns=0;i=47"));

    widget.setRootNode(root);
    widget.setBrowseChildren(root.nodeId, {alpha, beta}, QString());
    widget.setBrowseChildren(alpha.nodeId, {alphaLeaf}, QString());
    widget.setBrowseChildren(beta.nodeId, {betaLeaf}, QString());
    const QModelIndex rootIndex = tree->model()->index(0, 0);
    tree->expand(tree->model()->index(0, 0, rootIndex));
    tree->expand(tree->model()->index(1, 0, rootIndex));

    const QStringList held = widget.expandedNodeIds();
    QCOMPARE(held, QStringList({root.nodeId, alpha.nodeId, beta.nodeId}));

    widget.setRootNode(root);
    widget.restoreExpansion(held, QString());

    QSignalSpy browseSpy(&widget, &AddressSpaceWidget::browseRequested);
    widget.setBrowseChildren(root.nodeId, {alpha, beta}, QString());
    QCOMPARE(browseSpy.size(), 1);
    QCOMPARE(browseSpy.takeFirst().at(0).toString(), alpha.nodeId);

    widget.setBrowseChildren(alpha.nodeId, {alphaLeaf}, QString());
    QCOMPARE(browseSpy.size(), 1);
    QCOMPARE(browseSpy.takeFirst().at(0).toString(), beta.nodeId);

    widget.setBrowseChildren(beta.nodeId, {betaLeaf}, QString());
    QCOMPARE(widget.expandedNodeIds(), held);
}

///
/// \brief A branch whose browse fails still lets the remaining branches be restored.
///
void TestAddressSpaceWidget::restoreContinuesPastAFailedBranch()
{
    AddressSpaceWidget widget;
    auto *tree = widget.findChild<QTreeView *>(QStringLiteral("addressTree"));
    QVERIFY(tree);

    const OpcUaNodeInfo root = makeNode(QStringLiteral("ns=0;i=84"),
                                        QStringLiteral("Root"), QString(), true);
    const OpcUaNodeInfo alpha = makeNode(QStringLiteral("ns=2;s=Alpha"),
                                         QStringLiteral("Alpha"),
                                         QStringLiteral("ns=0;i=35"), true);
    const OpcUaNodeInfo beta = makeNode(QStringLiteral("ns=2;s=Beta"),
                                        QStringLiteral("Beta"),
                                        QStringLiteral("ns=0;i=35"), true);
    const OpcUaNodeInfo betaLeaf = makeNode(QStringLiteral("ns=2;s=BetaLeaf"),
                                            QStringLiteral("BetaLeaf"),
                                            QStringLiteral("ns=0;i=47"));

    widget.setRootNode(root);
    widget.restoreExpansion({root.nodeId, alpha.nodeId, beta.nodeId}, QString());

    QSignalSpy browseSpy(&widget, &AddressSpaceWidget::browseRequested);
    widget.setBrowseChildren(root.nodeId, {alpha, beta}, QString());
    QCOMPARE(browseSpy.size(), 1);
    QCOMPARE(browseSpy.takeFirst().at(0).toString(), alpha.nodeId);

    widget.setBrowseChildren(alpha.nodeId, {}, QStringLiteral("Browse failed."));
    QCOMPARE(browseSpy.size(), 1);
    QCOMPARE(browseSpy.takeFirst().at(0).toString(), beta.nodeId);

    widget.setBrowseChildren(beta.nodeId, {betaLeaf}, QString());
    QVERIFY(widget.expandedNodeIds().contains(beta.nodeId));
}

///
/// \brief Switching the language relabels the already shown node-info rows.
///
void TestAddressSpaceWidget::languageChangeRelabelsTheNodeInfoRows()
{
    AddressSpaceWidget widget;
    auto *nodeInfo = widget.findChild<QTableView *>(QStringLiteral("nodeInfoTable"));
    QVERIFY(nodeInfo);

    OpcUaNodeDetails details;
    details.nodeId = QStringLiteral("ns=3;i=1004");
    details.displayName = QStringLiteral("Sinusoid");
    widget.setNodeDetails(details);

    QAbstractItemModel *model = nodeInfo->model();
    QCOMPARE(model->data(model->index(0, 0)).toString(), QStringLiteral("Node Id"));
    QCOMPARE(model->data(model->index(0, 1)).toString(), details.nodeId);

    NodeInfoTranslator translator;
    QCoreApplication::installTranslator(&translator);
    QEvent languageChange(QEvent::LanguageChange);
    QCoreApplication::sendEvent(&widget, &languageChange);
    const QString label = model->data(model->index(0, 0)).toString();
    const QString value = model->data(model->index(0, 1)).toString();
    QCoreApplication::removeTranslator(&translator);

    QCOMPARE(label, QStringLiteral("Localized Node Id"));
    QCOMPARE(value, details.nodeId);
}

///
/// \brief Shown objects and variables ask for their server icons, which replace the node-class
///        icons in the colours the server gave them, grey glyphs included.
///
void TestAddressSpaceWidget::serverIconsReplaceNodeClassIcons()
{
    AddressSpaceWidget widget;
    auto *tree = widget.findChild<QTreeView *>(QStringLiteral("addressTree"));
    QVERIFY(tree);
    const OpcUaNodeInfo root = makeNode(QStringLiteral("ns=0;i=85"), QStringLiteral("Objects"),
                                        QString(), true);
    const OpcUaNodeInfo device = makeNode(QStringLiteral("ns=2;s=Device"), QStringLiteral("Device"),
                                          QStringLiteral("ns=0;i=35"), true);
    const OpcUaNodeInfo level = makeNode(QStringLiteral("ns=2;s=Level"), QStringLiteral("Level"));
    OpcUaNodeInfo units = makeNode(QStringLiteral("ns=2;s=Units"), QStringLiteral("Units"));
    units.typeDefinitionId = QString::fromLatin1(StandardNodeId::PropertyType);
    OpcUaNodeInfo start = makeNode(QStringLiteral("ns=2;s=Start"), QStringLiteral("Start"));
    start.nodeClass = OpcUa::Method;
    widget.setRootNode(root);

    QSignalSpy iconsSpy(&widget, &AddressSpaceWidget::iconsRequested);
    widget.setBrowseChildren(root.nodeId, {device, level, units, start}, QString());
    widget.setBrowseChildren(QStringLiteral("ns=2;s=NotShown"), {level}, QString());
    widget.setBrowseChildren(device.nodeId, {level}, QStringLiteral("BadNodeIdUnknown"));
    QCOMPARE(iconsSpy.size(), 1);
    QCOMPARE(iconsSpy.first().at(0).toStringList(), QStringList({device.nodeId, level.nodeId}));

    QImage glyph(32, 32, QImage::Format_ARGB32);
    glyph.fill(Qt::transparent);
    for (int y = 8; y < 24; ++y) {
        for (int x = 8; x < 24; ++x)
            glyph.setPixelColor(x, y, QColor(0x80, 0x80, 0x80));
    }
    QImage picture(32, 32, QImage::Format_ARGB32);
    picture.fill(Qt::red);
    for (int y = 16; y < 32; ++y) {
        for (int x = 0; x < 32; ++x)
            picture.setPixelColor(x, y, Qt::blue);
    }
    widget.setNodeIcon(level.nodeId, pngData(glyph));
    widget.setNodeIcon(device.nodeId, pngData(picture.scaled(256, 256)));
    widget.setNodeIcon(level.nodeId, QByteArrayLiteral("not an image"));

    const QModelIndex rootIndex = tree->model()->index(0, 0);
    const QModelIndex deviceIndex = tree->model()->index(0, 0, rootIndex);
    const QModelIndex levelIndex = tree->model()->index(1, 0, rootIndex);
    const QIcon levelIcon = tree->model()->data(levelIndex, Qt::DecorationRole).value<QIcon>();
    QCOMPARE(levelIcon.pixmap(32, 32).toImage().pixelColor(16, 16), QColor(0x80, 0x80, 0x80));
    QVERIFY(levelIcon.pixmap(32, 32).toImage().pixelColor(2, 2).alpha() == 0);

    const QImage deviceImage =
        tree->model()->data(deviceIndex, Qt::DecorationRole).value<QIcon>().pixmap(64, 64).toImage();
    QCOMPARE(deviceImage.size(), QSize(64, 64));
    QCOMPARE(deviceImage.pixelColor(32, 8), QColor(Qt::red));
    QCOMPARE(deviceImage.pixelColor(32, 56), QColor(Qt::blue));

    QImage statusDot(32, 32, QImage::Format_ARGB32);
    statusDot.fill(Qt::transparent);
    for (int y = 8; y < 24; ++y) {
        for (int x = 8; x < 24; ++x)
            statusDot.setPixelColor(x, y, QColor(0x22, 0xc5, 0x5e));
    }
    widget.setNodeIcon(start.nodeId, pngData(statusDot));
    const QModelIndex startIndex = tree->model()->index(3, 0, rootIndex);
    QCOMPARE(tree->model()->data(startIndex, Qt::DecorationRole).value<QIcon>().pixmap(32, 32).toImage()
                 .pixelColor(16, 16),
             QColor(0x22, 0xc5, 0x5e));

    const QColor inactive(0x9c, 0xa3, 0xaf);
    for (int y = 8; y < 24; ++y) {
        for (int x = 8; x < 24; ++x)
            statusDot.setPixelColor(x, y, inactive);
    }
    widget.setNodeIcon(start.nodeId, pngData(statusDot));
    QCOMPARE(tree->model()->data(startIndex, Qt::DecorationRole).value<QIcon>().pixmap(32, 32).toImage()
                 .pixelColor(16, 16),
             inactive);

    widget.setOffline(true);
    QVERIFY(isGreyscale(tree->model()->data(deviceIndex, Qt::DecorationRole).value<QIcon>()));
}

///
/// \brief On a selected row a server icon that barely stands out from the selection takes the
///        highlighted text colour, while one that stands out keeps its own colours.
///
void TestAddressSpaceWidget::selectedServerIconsStayLegible()
{
    AddressSpaceWidget widget;
    auto *tree = widget.findChild<QTreeView *>(QStringLiteral("addressTree"));
    QVERIFY(tree);
    QPalette palette = tree->palette();
    palette.setColor(QPalette::Highlight, QColor(0x1f, 0x6b, 0x7a));
    palette.setColor(QPalette::HighlightedText, Qt::white);
    tree->setPalette(palette);

    const OpcUaNodeInfo root = makeNode(QStringLiteral("ns=0;i=85"), QStringLiteral("Objects"),
                                        QString(), true);
    const OpcUaNodeInfo speed = makeNode(QStringLiteral("ns=2;s=Speed"), QStringLiteral("Speed"));
    const OpcUaNodeInfo running = makeNode(QStringLiteral("ns=2;s=Running"), QStringLiteral("Running"));
    const OpcUaNodeInfo dark = makeNode(QStringLiteral("ns=2;s=Dark"), QStringLiteral("Dark"));
    widget.setRootNode(root);
    widget.setBrowseChildren(root.nodeId, {speed, running, dark}, QString());

    widget.setNodeIcon(speed.nodeId, squarePng(QColor(0x80, 0x80, 0x80)));
    widget.setNodeIcon(running.nodeId, squarePng(QColor(0x22, 0xc5, 0x5e)));
    widget.setNodeIcon(dark.nodeId, squarePng(QColor(0x01, 0x01, 0x01)));

    const QModelIndex rootIndex = tree->model()->index(0, 0);
    const auto selectedCenter = [&](int row) {
        return tree->model()->data(tree->model()->index(row, 0, rootIndex), Qt::DecorationRole)
            .value<QIcon>().pixmap(QSize(32, 32), QIcon::Selected).toImage();
    };
    const QImage speedImage = selectedCenter(0);
    QCOMPARE(speedImage.pixelColor(16, 16), QColor(Qt::white));
    QCOMPARE(speedImage.pixelColor(2, 2).alpha(), 0);
    QCOMPARE(selectedCenter(1).pixelColor(16, 16), QColor(0x22, 0xc5, 0x5e));
    QCOMPARE(selectedCenter(2).pixelColor(16, 16), QColor(0x01, 0x01, 0x01));
}

///
/// \brief Standard folders offer the application tree and live values require explicit selection.
///
void TestAddressSpaceWidget::exportScopeAndDefaults()
{
    NodeSetExportDialog standard(nullptr, "ns=0;i=85", {}, nullptr);
    auto *scope = standard.findChild<QComboBox *>("scope");
    QVERIFY(scope);
    QVERIFY(!scope->isEnabled());
    QCOMPARE(scope->currentIndex(), 1);
    NodeSetExportDialog branch(nullptr, "ns=2;s=Pump", {}, nullptr);
    scope = branch.findChild<QComboBox *>("scope");
    auto *values = branch.findChild<QCheckBox *>("values");
    auto *server = branch.findChild<QCheckBox *>("skipServer");
    auto *progress = branch.findChild<QProgressBar *>("progress");
    QVERIFY(progress);
    QVERIFY(!progress->isTextVisible());
    QVERIFY(scope && values && server);
    QVERIFY(scope->isEnabled());
    QCOMPARE(scope->currentIndex(), 0);
    QVERIFY(!values->isChecked());
    QVERIFY(!server->isEnabled());
    scope->setCurrentIndex(1);
    QVERIFY(server->isEnabled());
    QVERIFY(server->isChecked());
}

///
/// \brief The path spans the row between the count and the progress bar without moving either.
///
void TestAddressSpaceWidget::exportPathBelowCounter()
{
    NodeSetExportDialog dialog(nullptr, "ns=2;i=101", {}, nullptr);
    auto *counter = dialog.findChild<QLabel *>("status");
    auto *node = dialog.findChild<ElidedLabel *>("currentNode");
    auto *bar = dialog.findChild<QProgressBar *>("progress");
    QVERIFY(counter && node && bar);
    QVERIFY(bar->isHidden());
    dialog.show();
    QVERIFY(counter->isVisible() && node->isVisible());
    QVERIFY(!counter->text().isEmpty() && !node->text().isEmpty());
    QCOMPARE(counter->foregroundRole(), QPalette::PlaceholderText);
    QCOMPARE(node->foregroundRole(), QPalette::PlaceholderText);
    QVERIFY(node->y() > counter->geometry().bottom());
    const QPoint hintPosition = node->pos();
    const QSize initialSize = dialog.size();
    QVERIFY(QMetaObject::invokeMethod(&dialog, "updateProgress", 0, 0, QString()));
    QCoreApplication::processEvents();
    QCOMPARE(dialog.size(), initialSize);
    QCOMPARE(counter->foregroundRole(), QPalette::WindowText);
    QVERIFY(node->text().isEmpty());
    QCOMPARE(node->pos(), hintPosition);
    const QString path = "Objects/Pump/" + QString(300, 'X');
    QVERIFY(QMetaObject::invokeMethod(&dialog, "updateProgress", 42, 0, path));
    QCOMPARE(bar->minimum(), 0);
    QCOMPARE(bar->maximum(), 0);
    QVERIFY(counter->text().contains("42"));
    QTRY_VERIFY(node->isElided());
    QCOMPARE(dialog.size(), initialSize);
    const QPoint countingPosition = node->pos();
    const QRect barGeometry = bar->geometry();
    QVERIFY(bar->isVisible());
    QVERIFY(node->y() > counter->geometry().bottom());
    QVERIFY(bar->y() > node->geometry().bottom());
    QCOMPARE(node->x(), counter->x());
    QCOMPARE(node->width(), counter->width());
    QCOMPARE(node->width(), bar->width());
    QVERIFY(QMetaObject::invokeMethod(&dialog, "updateProgress", 0, 883, path));
    const int maximum = bar->maximum();
    QVERIFY(maximum > 0);
    QCOMPARE(bar->value(), 0);
    QSignalSpy steps(bar, &QProgressBar::valueChanged);
    QVERIFY(QMetaObject::invokeMethod(&dialog, "updateProgress", 80, 883, path));
    QTRY_COMPARE(bar->value(), 80 * maximum / 883);
    QVERIFY(steps.size() > 1);
    int previous = 0;
    for (const auto &step : steps) {
        QVERIFY(step.first().toInt() > previous);
        previous = step.first().toInt();
    }
    QCOMPARE(node->pos(), countingPosition);
    QTRY_VERIFY(node->isElided());
    QCOMPARE(dialog.size(), initialSize);
    QCOMPARE(node->text(), path);
    QCOMPARE(node->foregroundRole(), QPalette::PlaceholderText);
    QCOMPARE(node->toolTip(), node->text());
    QCOMPARE(bar->geometry(), barGeometry);
    QVERIFY(counter->text().contains("80"));
    QVERIFY(counter->text().contains("883"));
    const QPoint position = node->pos();
    const QString next = "Objects/Data/Conditions/CycleComplete";
    QVERIFY(QMetaObject::invokeMethod(&dialog, "updateProgress", 100, 883, next));
    QCOMPARE(node->text(), next);
    QCOMPARE(bar->maximum(), maximum);
    QTRY_COMPARE(bar->value(), 100 * maximum / 883);
    QTRY_VERIFY(!node->isElided());
    QCOMPARE(node->pos(), position);
    QVERIFY(QMetaObject::invokeMethod(&dialog, "updateProgress", 12345, 123456, next));
    QCoreApplication::processEvents();
    QCOMPARE(node->pos(), position);
    QCOMPARE(bar->geometry(), barGeometry);
    QVERIFY(counter->width() >= counter->sizeHint().width());
    QVERIFY(QMetaObject::invokeMethod(&dialog, "updateProgress", 123456, 123456, next));
    QTRY_COMPARE(bar->value(), maximum);
    QCOMPARE(dialog.size(), initialSize);
}

QTEST_MAIN(TestAddressSpaceWidget)

#include "test_addressspacewidget.moc"
