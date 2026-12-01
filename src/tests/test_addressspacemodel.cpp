// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file test_addressspacemodel.cpp
/// \brief Tests the lazy OPC UA address-space tree model.
///

#include <QApplication>
#include <QBrush>
#include <QIcon>
#include <QImage>
#include <QMimeData>
#include <QPalette>
#include <QScopedPointer>
#include <QSignalSpy>
#include <QTest>

#include "models/addressspacemimedata.h"
#include "models/addressspacemodel.h"
#include "opcua/standardnodeid.h"

namespace {

///
/// \brief Builds a browsable root node for the address space tests.
/// \return Root node metadata.
///
OpcUaNodeInfo makeRoot()
{
    OpcUaNodeInfo root;
    root.nodeId = QString::fromLatin1(StandardNodeId::ObjectsFolder);
    root.displayName = QStringLiteral("Root");
    root.typeDefinitionId = QString::fromLatin1(StandardNodeId::FolderType);
    root.nodeClass = OpcUa::Object;
    root.hasChildren = true;
    return root;
}

} // namespace

///
/// \brief Unit tests for AddressSpaceModel.
///
class TestAddressSpaceModel : public QObject
{
    Q_OBJECT

private slots:
    void fetchMoreEmitsBrowseOnce();
    void browseFailedAllowsRetry();
    void leafDoesNotFetch();
    void findByNodeIdAndDisplayName();
    void setChildrenDeduplicatesNodeIds();
    void dragMimeIncludesNodesWithNodeId();
    void iconTypesDistinguishFoldersAndObjects();
    void dataRolesAndTreeOps();
    void offlineKeepsNodesButStopsBrowsing();
    void nodeImagesReachTheIconProvider();
};

///
/// \brief fetchMore requests a browse once; a second call is a no-op.
///
void TestAddressSpaceModel::fetchMoreEmitsBrowseOnce()
{
    AddressSpaceModel model;
    model.setRootNode(makeRoot());

    const QModelIndex rootIndex = model.index(0, 0);
    QVERIFY(model.canFetchMore(rootIndex));

    QSignalSpy browseSpy(&model, &AddressSpaceModel::browseRequested);
    model.fetchMore(rootIndex);
    model.fetchMore(rootIndex);
    QCOMPARE(browseSpy.size(), 1);
}

///
/// \brief A failed browse clears the in-flight flag so the node can be retried.
///
void TestAddressSpaceModel::browseFailedAllowsRetry()
{
    AddressSpaceModel model;
    model.setRootNode(makeRoot());

    const QModelIndex rootIndex = model.index(0, 0);
    model.fetchMore(rootIndex);
    QVERIFY(!model.canFetchMore(rootIndex));

    model.setBrowseFailed(makeRoot().nodeId);
    QVERIFY(model.canFetchMore(rootIndex));
}

///
/// \brief A node declared without children never offers a fetch.
///
void TestAddressSpaceModel::leafDoesNotFetch()
{
    AddressSpaceModel model;
    OpcUaNodeInfo leaf = makeRoot();
    leaf.hasChildren = false;
    model.setRootNode(leaf);

    const QModelIndex rootIndex = model.index(0, 0);
    QVERIFY(!model.canFetchMore(rootIndex));
    QVERIFY(!model.hasChildren(rootIndex));
}

///
/// \brief findByNodeId and findFirst locate nodes after children are applied.
///
void TestAddressSpaceModel::findByNodeIdAndDisplayName()
{
    AddressSpaceModel model;
    model.setRootNode(makeRoot());
    model.fetchMore(model.index(0, 0));

    OpcUaNodeInfo child;
    child.nodeId = QStringLiteral("ns=0;i=85");
    child.displayName = QStringLiteral("Objects");
    child.nodeClass = 1;
    model.setChildren(makeRoot().nodeId, {child});

    const QModelIndex byId = model.findByNodeId(child.nodeId);
    QVERIFY(byId.isValid());
    QCOMPARE(model.nodeInfo(byId).displayName, child.displayName);
    QCOMPARE(model.nodeInfo(byId).displayPath, QStringLiteral("Root/Objects"));

    const QModelIndex byName = model.findFirst(child.displayName);
    QVERIFY(byName.isValid());
    QCOMPARE(byName, byId);

    QVERIFY(!model.findByNodeId(QStringLiteral("ns=0;i=9999")).isValid());
}

///
/// \brief setChildren keeps one sibling for repeated NodeIds.
///
void TestAddressSpaceModel::setChildrenDeduplicatesNodeIds()
{
    AddressSpaceModel model;
    model.setRootNode(makeRoot());

    OpcUaNodeInfo first;
    first.nodeId = QStringLiteral("ns=2;s=MyDevice");
    first.displayName = QStringLiteral("MyDevice");
    first.referenceTypeId = QStringLiteral("ns=0;i=47");
    first.nodeClass = 1;

    OpcUaNodeInfo duplicate = first;
    duplicate.referenceTypeId = QStringLiteral("ns=0;i=35");

    OpcUaNodeInfo sameNameDifferentNode;
    sameNameDifferentNode.nodeId = QStringLiteral("ns=2;s=OtherDevice");
    sameNameDifferentNode.displayName = QStringLiteral("MyDevice");
    sameNameDifferentNode.nodeClass = 1;

    model.setChildren(makeRoot().nodeId, {first, duplicate, sameNameDifferentNode});

    const QModelIndex rootIndex = model.index(0, 0);
    QCOMPARE(model.rowCount(rootIndex), 2);
    QCOMPARE(model.nodeInfo(model.index(0, 0, rootIndex)).referenceTypeId,
             first.referenceTypeId);
    QCOMPARE(model.nodeInfo(model.index(1, 0, rootIndex)).nodeId,
             sameNameDifferentNode.nodeId);
}

///
/// \brief Drag MIME is exported for any node that carries a NodeId.
///
void TestAddressSpaceModel::dragMimeIncludesNodesWithNodeId()
{
    AddressSpaceModel model;
    model.setRootNode(makeRoot());

    OpcUaNodeInfo variable;
    variable.nodeId = QStringLiteral("ns=2;s=Temperature");
    variable.browseName = QStringLiteral("2:Temperature");
    variable.displayName = QStringLiteral("Temperature");
    variable.nodeClass = OpcUa::Variable;
    variable.historizing = true;
    variable.dataTypeId = QStringLiteral("ns=0;i=11");
    variable.valueRank = -1;

    OpcUaNodeInfo object;
    object.nodeId = QStringLiteral("ns=2;s=Device");
    object.displayName = QStringLiteral("Device");
    object.typeDefinitionId = QStringLiteral("ns=0;i=58");
    object.nodeClass = OpcUa::Object;
    object.eventNotifier = OpcUa::SubscribeToEvents | OpcUa::HistoryRead;

    model.setChildren(makeRoot().nodeId, {variable, object});

    const QModelIndex root = model.index(0, 0);
    const QModelIndex variableIndex = model.index(0, 0, root);
    const QModelIndex objectIndex = model.index(1, 0, root);
    QVERIFY(model.mimeTypes().contains(AddressSpaceMime::nodeMimeType()));
    QVERIFY(model.supportedDragActions().testFlag(Qt::CopyAction));
    QVERIFY(model.flags(variableIndex).testFlag(Qt::ItemIsDragEnabled));
    QVERIFY(model.flags(objectIndex).testFlag(Qt::ItemIsDragEnabled));

    QScopedPointer<QMimeData> variableMime(model.mimeData({variableIndex}));
    OpcUaNodeInfo decoded;
    QVERIFY(AddressSpaceMime::decodeNode(variableMime.data(), &decoded));
    QCOMPARE(decoded.nodeId, variable.nodeId);
    QCOMPARE(decoded.displayName, variable.displayName);
    QCOMPARE(decoded.displayPath, QStringLiteral("Root/Temperature"));
    QCOMPARE(decoded.nodeClass, variable.nodeClass);
    QCOMPARE(decoded.historizing, variable.historizing);
    QCOMPARE(decoded.dataTypeId, variable.dataTypeId);
    QCOMPARE(decoded.valueRank, variable.valueRank);

    QScopedPointer<QMimeData> objectMime(model.mimeData({objectIndex}));
    QVERIFY(AddressSpaceMime::decodeNode(objectMime.data(), &decoded));
    QCOMPARE(decoded.nodeId, object.nodeId);
    QCOMPARE(decoded.typeDefinitionId, object.typeDefinitionId);
    QCOMPARE(decoded.nodeClass, object.nodeClass);
    QCOMPARE(decoded.eventNotifier, object.eventNotifier);

    QScopedPointer<QMimeData> selectionMime(
        model.mimeData({objectIndex, QModelIndex(), variableIndex, objectIndex}));
    const auto nodes = AddressSpaceMime::decodeNodes(selectionMime.data());
    QCOMPARE(nodes.size(), 2);
    QCOMPARE(nodes.at(0).nodeId, object.nodeId);
    QCOMPARE(nodes.at(1).nodeId, variable.nodeId);
    QVERIFY(!AddressSpaceMime::decodeNode(selectionMime.data(), &decoded));

    const QString mimeType = AddressSpaceMime::nodeMimeType();
    QByteArray payload = selectionMime->data(mimeType);
    payload.chop(1);
    selectionMime->setData(mimeType, payload);
    QVERIFY(AddressSpaceMime::decodeNodes(selectionMime.data()).isEmpty());
}

///
/// \brief FolderType objects use folder icons, other objects use node icons and
///        PropertyType variables use property icons.
///
void TestAddressSpaceModel::iconTypesDistinguishFoldersAndObjects()
{
    AddressSpaceModel model;
    model.setRootNode(makeRoot());

    OpcUaNodeInfo folder;
    folder.nodeId = QStringLiteral("ns=0;i=23470");
    folder.displayName = QStringLiteral("Locations");
    folder.typeDefinitionId = QString::fromLatin1(StandardNodeId::FolderType);
    folder.nodeClass = OpcUa::Object;

    OpcUaNodeInfo server;
    server.nodeId = QStringLiteral("ns=0;i=2253");
    server.displayName = QStringLiteral("Server");
    server.typeDefinitionId = QStringLiteral("ns=0;i=2004");
    server.nodeClass = OpcUa::Object;

    OpcUaNodeInfo baseObject;
    baseObject.nodeId = QStringLiteral("ns=2;s=Robot");
    baseObject.displayName = QStringLiteral("Robot");
    baseObject.typeDefinitionId = QStringLiteral("ns=0;i=58");
    baseObject.nodeClass = OpcUa::Object;

    OpcUaNodeInfo unknownObject;
    unknownObject.nodeId = QStringLiteral("ns=2;s=Unknown");
    unknownObject.displayName = QStringLiteral("Unknown");
    unknownObject.nodeClass = OpcUa::Object;

    OpcUaNodeInfo variable;
    variable.nodeId = QStringLiteral("ns=2;s=Temperature");
    variable.displayName = QStringLiteral("Temperature");
    variable.nodeClass = OpcUa::Variable;

    OpcUaNodeInfo property;
    property.nodeId = QStringLiteral("ns=2;s=EngineeringUnits");
    property.displayName = QStringLiteral("EngineeringUnits");
    property.typeDefinitionId = QString::fromLatin1(StandardNodeId::PropertyType);
    property.nodeClass = OpcUa::Variable;

    OpcUaNodeInfo method;
    method.nodeId = QStringLiteral("ns=2;s=Start");
    method.displayName = QStringLiteral("Start");
    method.nodeClass = OpcUa::Method;

    model.setChildren(makeRoot().nodeId,
                      {folder, server, baseObject, unknownObject, variable, property, method});

    QVector<AddressSpaceItem::NodeType> iconTypes;
    model.setIconProvider([&iconTypes](AddressSpaceItem::NodeType type, const QImage &) {
        iconTypes.append(type);
        return QIcon();
    });

    const QModelIndex root = model.index(0, 0);
    model.data(root, Qt::DecorationRole);
    for (int row = 0; row < model.rowCount(root); ++row)
        model.data(model.index(row, 0, root), Qt::DecorationRole);

    const QVector<AddressSpaceItem::NodeType> expected = {
        AddressSpaceItem::NodeType::Folder,
        AddressSpaceItem::NodeType::Folder,
        AddressSpaceItem::NodeType::Node,
        AddressSpaceItem::NodeType::Node,
        AddressSpaceItem::NodeType::Node,
        AddressSpaceItem::NodeType::Variable,
        AddressSpaceItem::NodeType::Property,
        AddressSpaceItem::NodeType::Method,
    };
    QCOMPARE(iconTypes, expected);
}

///
/// \brief AddressSpaceModel: data roles, the parent chain, icons and tree edits.
///
void TestAddressSpaceModel::dataRolesAndTreeOps()
{
    AddressSpaceModel model;

    const QVector<AddressSpaceItem> items = {
        {QStringLiteral("Objects"), AddressSpaceItem::NodeType::Folder,
         {{QStringLiteral("Temp"), AddressSpaceItem::NodeType::Variable, {}}}},
        {QStringLiteral("DoIt"), AddressSpaceItem::NodeType::Method, {}},
        {QStringLiteral("Plain"), AddressSpaceItem::NodeType::Node, {}},
    };
    model.setItems(items);
    QCOMPARE(model.rowCount(), 3);

    const QModelIndex folder = model.index(0, 0);
    const QModelIndex method = model.index(1, 0);
    const QModelIndex temp = model.index(0, 0, folder);
    QVERIFY(temp.isValid());

    QCOMPARE(model.parent(temp), folder);
    QVERIFY(!model.parent(folder).isValid());
    QVERIFY(!model.parent(QModelIndex()).isValid());

    QCOMPARE(model.data(folder, Qt::DisplayRole).toString(), QStringLiteral("Objects"));
    QCOMPARE(model.data(folder, Qt::ToolTipRole).toString(),
             model.data(folder, Qt::UserRole).toString());
    QVERIFY(!model.data(folder, Qt::SizeHintRole).isValid());
    QVERIFY(!model.data(QModelIndex()).isValid());

    QVERIFY(!model.data(folder, Qt::DecorationRole).isValid());
    model.setIconProvider([](AddressSpaceItem::NodeType, const QImage &) { return QIcon(); });
    model.data(folder, Qt::DecorationRole);
    model.data(temp, Qt::DecorationRole);
    model.data(method, Qt::DecorationRole);

    QVERIFY(!model.index(99, 0).isValid());
    QVERIFY(!model.findFirst(QStringLiteral("nope")).isValid());
    QVERIFY(!model.canFetchMore(QModelIndex()));
    model.setChildren(QStringLiteral("does-not-exist"), {});

    model.setRootNode(makeRoot());
    const QModelIndex rootIndex = model.index(0, 0);
    model.fetchMore(rootIndex);

    OpcUaNodeInfo first;
    first.nodeId = QStringLiteral("ns=0;i=85");
    first.displayName = QStringLiteral("Objects");
    first.nodeClass = 1;
    model.setChildren(makeRoot().nodeId, {first});
    QCOMPARE(model.rowCount(rootIndex), 1);

    OpcUaNodeInfo second;
    second.nodeId = QStringLiteral("ns=0;i=86");
    second.displayName = QStringLiteral("Types");
    second.nodeClass = 1;
    model.setChildren(makeRoot().nodeId, {second});
    QCOMPARE(model.rowCount(rootIndex), 1);
    QCOMPARE(model.findByNodeId(second.nodeId).isValid(), true);

    model.clear();
    QCOMPARE(model.rowCount(), 0);
}

///
/// \brief A lost connection greys the browsed nodes out instead of dropping them (issue #7).
///
void TestAddressSpaceModel::offlineKeepsNodesButStopsBrowsing()
{
    AddressSpaceModel model;
    model.setRootNode(makeRoot());

    OpcUaNodeInfo child;
    child.nodeId = QStringLiteral("ns=2;s=Device");
    child.displayName = QStringLiteral("Device");
    child.nodeClass = OpcUa::Object;
    child.hasChildren = true;
    model.setChildren(makeRoot().nodeId, {child});

    const QModelIndex rootIndex = model.index(0, 0);
    const QModelIndex childIndex = model.index(0, 0, rootIndex);
    QVERIFY(!model.isOffline());
    QVERIFY(!model.data(childIndex, Qt::ForegroundRole).isValid());

    QSignalSpy foregroundSpy(&model, &AddressSpaceModel::dataChanged);
    QSignalSpy browseSpy(&model, &AddressSpaceModel::browseRequested);
    model.setOffline(true);

    QVERIFY(model.isOffline());
    QCOMPARE(model.rowCount(rootIndex), 1);
    QVERIFY(foregroundSpy.size() >= 2);
    QCOMPARE(model.data(childIndex, Qt::ForegroundRole).value<QBrush>().color(),
             qApp->palette().color(QPalette::Disabled, QPalette::Text));
    QVERIFY(!model.flags(childIndex).testFlag(Qt::ItemIsDragEnabled));
    QVERIFY(!model.canFetchMore(childIndex));
    model.fetchMore(childIndex);
    QCOMPARE(browseSpy.size(), 0);

    model.setOffline(false);
    QVERIFY(!model.data(childIndex, Qt::ForegroundRole).isValid());
    QVERIFY(model.flags(childIndex).testFlag(Qt::ItemIsDragEnabled));
    QVERIFY(model.canFetchMore(childIndex));
    model.fetchMore(childIndex);
    QCOMPARE(browseSpy.size(), 1);
}

///
/// \brief A node's server image reaches the icon provider, survives a refresh and goes with the tree.
///
void TestAddressSpaceModel::nodeImagesReachTheIconProvider()
{
    AddressSpaceModel model;
    model.setRootNode(makeRoot());
    OpcUaNodeInfo level;
    level.nodeId = QStringLiteral("ns=2;s=Level");
    level.displayName = QStringLiteral("Level");
    level.nodeClass = OpcUa::Variable;
    model.setChildren(makeRoot().nodeId, {level});
    QImage seenImage;
    model.setIconProvider([&seenImage](AddressSpaceItem::NodeType, const QImage &image) {
        seenImage = image;
        return QIcon();
    });
    QImage gauge(16, 16, QImage::Format_ARGB32);
    gauge.fill(Qt::red);

    QSignalSpy changedSpy(&model, &AddressSpaceModel::dataChanged);
    model.setNodeImage(level.nodeId, gauge);
    model.setNodeImage(QStringLiteral("ns=2;s=NotShown"), gauge);

    QCOMPARE(changedSpy.size(), 1);
    const QModelIndex levelIndex = model.findByNodeId(level.nodeId);
    QCOMPARE(changedSpy.first().at(0).toModelIndex(), levelIndex);
    QCOMPARE(changedSpy.first().at(2).value<QList<int>>(), QList<int>({Qt::DecorationRole}));
    model.data(levelIndex, Qt::DecorationRole);
    QCOMPARE(seenImage, gauge);

    model.setChildren(makeRoot().nodeId, {level});
    model.data(model.findByNodeId(level.nodeId), Qt::DecorationRole);
    QCOMPARE(seenImage, gauge);

    model.setNodeImage(level.nodeId, QImage());
    model.data(model.findByNodeId(level.nodeId), Qt::DecorationRole);
    QVERIFY(seenImage.isNull());

    model.setNodeImage(level.nodeId, gauge);
    model.setRootNode(makeRoot());
    model.setChildren(makeRoot().nodeId, {level});
    model.data(model.findByNodeId(level.nodeId), Qt::DecorationRole);
    QVERIFY(seenImage.isNull());

    model.setNodeImage(level.nodeId, gauge);
    model.clear();
    model.setRootNode(makeRoot());
    model.setChildren(makeRoot().nodeId, {level});
    model.data(model.findByNodeId(level.nodeId), Qt::DecorationRole);
    QVERIFY(seenImage.isNull());
}

QTEST_MAIN(TestAddressSpaceModel)

#include "test_addressspacemodel.moc"
