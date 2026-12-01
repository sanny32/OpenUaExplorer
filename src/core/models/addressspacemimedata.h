// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file addressspacemimedata.h
/// \brief Declares drag MIME helpers for OPC UA address-space nodes.
///

#pragma once

#include <QString>
#include <QVector>

#include "opcua/opcuatypes.h"

class QMimeData;

///
/// \brief MIME helpers for address-space node drag data.
///
namespace AddressSpaceMime {

///
/// \brief Returns the MIME type used for an OPC UA address-space node.
/// \return MIME type string.
///
QString nodeMimeType();

///
/// \brief Builds MIME data for one OPC UA address-space node.
/// \param node Node to encode.
/// \return MIME data owned by the caller.
///
QMimeData *createNodeMimeData(const OpcUaNodeInfo &node);

///
/// \brief Builds MIME data for a selection of OPC UA address-space nodes.
/// \param nodes Nodes in drag order.
/// \return MIME data owned by the caller.
///
QMimeData *createNodesMimeData(const QVector<OpcUaNodeInfo> &nodes);

///
/// \brief Decodes a single-node drop.
/// \param mimeData MIME data to read.
/// \param node Destination for the decoded node.
/// \return True when the MIME data contains exactly one complete node.
///
bool decodeNode(const QMimeData *mimeData, OpcUaNodeInfo *node);

///
/// \brief Decodes all dragged OPC UA address-space nodes.
/// \param mimeData MIME data to read.
/// \return Dragged nodes, or an empty list for missing or malformed data.
///
QVector<OpcUaNodeInfo> decodeNodes(const QMimeData *mimeData);

} // namespace AddressSpaceMime
