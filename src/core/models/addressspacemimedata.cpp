// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file addressspacemimedata.cpp
/// \brief Implements drag MIME helpers for OPC UA address-space nodes.
///

#include "addressspacemimedata.h"

#include <QDataStream>
#include <QIODevice>
#include <QMimeData>

#include <utility>

///
/// \brief Returns the MIME type used for an OPC UA address-space node.
/// \return MIME type string.
///
QString AddressSpaceMime::nodeMimeType()
{
    return QStringLiteral("application/x-ouaexp-address-space-node");
}

///
/// \brief Builds MIME data for one OPC UA address-space node.
/// \param node Node to encode.
/// \return MIME data owned by the caller.
///
QMimeData *AddressSpaceMime::createNodeMimeData(const OpcUaNodeInfo &node)
{
    return createNodesMimeData({node});
}

///
/// \brief Builds MIME data for a selection of OPC UA address-space nodes.
/// \param nodes Nodes in drag order.
/// \return MIME data owned by the caller.
///
QMimeData *AddressSpaceMime::createNodesMimeData(const QVector<OpcUaNodeInfo> &nodes)
{
    auto *mimeData = new QMimeData;
    if (nodes.isEmpty())
        return mimeData;

    QByteArray payload;
    QDataStream stream(&payload, QIODevice::WriteOnly);
    for (const OpcUaNodeInfo &node : nodes) {
        stream << node.nodeId
               << node.browseName
               << node.displayName
               << node.displayPath
               << node.referenceTypeId
               << node.typeDefinitionId
               << node.nodeClass
               << node.dataTypeId
               << node.valueRank
               << node.eventNotifier
               << node.historizing
               << node.hasChildren;
    }

    mimeData->setData(nodeMimeType(), payload);
    return mimeData;
}

///
/// \brief Decodes a single-node drop.
/// \param mimeData MIME data to read.
/// \param node Destination for the decoded node.
/// \return True when the MIME data contains exactly one complete node.
///
bool AddressSpaceMime::decodeNode(const QMimeData *mimeData, OpcUaNodeInfo *node)
{
    if (!node)
        return false;

    const QVector<OpcUaNodeInfo> nodes = decodeNodes(mimeData);
    if (nodes.size() != 1)
        return false;

    *node = nodes.constFirst();
    return true;
}

///
/// \brief Decodes all dragged OPC UA address-space nodes.
/// \param mimeData MIME data to read.
/// \return Dragged nodes, or an empty list for missing or malformed data.
///
QVector<OpcUaNodeInfo> AddressSpaceMime::decodeNodes(const QMimeData *mimeData)
{
    if (!mimeData || !mimeData->hasFormat(nodeMimeType()))
        return {};

    QDataStream stream(mimeData->data(nodeMimeType()));
    QVector<OpcUaNodeInfo> nodes;
    while (!stream.atEnd()) {
        OpcUaNodeInfo node;
        stream >> node.nodeId
               >> node.browseName
               >> node.displayName
               >> node.displayPath
               >> node.referenceTypeId
               >> node.typeDefinitionId
               >> node.nodeClass
               >> node.dataTypeId
               >> node.valueRank
               >> node.eventNotifier
               >> node.historizing
               >> node.hasChildren;
        if (stream.status() != QDataStream::Ok)
            return {};
        nodes.append(std::move(node));
    }
    return nodes;
}
