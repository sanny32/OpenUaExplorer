// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file nodesetexporter.h
/// \brief Snapshot of local OPC UA instances and their data types.
///

#pragma once

#include <QOpcUaNode>
#include <QOpcUaQualifiedName>

namespace NodeSet {

struct Options
{
    QString rootId;
    bool values = false;
    bool dataTypes = true;
    bool skipServer = true;
    QString rootPath;
};

struct Reference
{
    QString type;
    QString target;
};

struct Node
{
    QString id;
    QOpcUa::NodeClass kind = QOpcUa::NodeClass::Undefined;
    QOpcUaQualifiedName name;
    QString displayName;
    QString description;
    QList<Reference> parents;
    QString typeDefinition;
    QString dataType;
    int rank = -1;
    QStringList dimensions;
    int access = 1;
    QVariant value;
    QVariant definition;
};

///
/// \brief Writes a self-contained NodeSet2 snapshot, leaving the destination intact on failure.
/// \param omitted Number of values without a supported XML representation.
/// \return Error message, empty on success.
///
QString save(const QString &path, const QStringList &uris, const QList<Node> &nodes, int &omitted);

}
