// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file nodesetcrawler.cpp
/// \brief Reads hierarchy edges and attributes independently of interactive browser requests.
///

#include "nodesetcrawler.h"

#include <QOpcUaArgument>
#include <QOpcUaClient>
#include <QOpcUaStructureDefinition>
#include <QOpcUaStructureField>

namespace {
using Kind = QOpcUa::NodeClass;
using Attr = QOpcUa::NodeAttribute;

///
/// \brief Namespace zero is provided by the destination server.
///
bool standard(const QString &id)
{
    return !id.startsWith("ns=") || id.startsWith("ns=0;");
}

///
/// \brief Method signatures are metadata stored in property values.
///
bool signature(const NodeSet::Node &node)
{
    return node.name.namespaceIndex() == 0
        && (node.name.name() == "InputArguments" || node.name.name() == "OutputArguments");
}
}

///
/// \brief Binds a single export to the original client session.
///
NodeSetCrawler::NodeSetCrawler(QOpcUaClient *client, int timeoutMs, QObject *parent)
    : QObject(parent), _client(client)
{
    _timer.setInterval(qMax(1000, timeoutMs));
    _timer.setSingleShot(true);
    connect(&_timer, &QTimer::timeout, this, [this] { fail(tr("The server request timed out.")); });
    if (client) {
        connect(client, &QOpcUaClient::disconnected, this, [this] { fail(tr("Disconnected.")); });
        connect(client, &QObject::destroyed, this, [this] { fail(tr("Disconnected.")); });
    }
}

///
/// \brief Reads the selected hierarchy and saves it only after a complete crawl.
///
void NodeSetCrawler::start(const NodeSet::Options &options, const QString &path)
{
    if (_done || !_nodes.isEmpty())
        return;
    if (!_client || _client->state() != QOpcUaClient::Connected)
        return fail(tr("Disconnected."));
    _options = options;
    _path = path;
    const QString root = standard(options.rootId) ? "ns=0;i=85" : options.rootId;
    enqueue(root, Kind::Undefined);
    if (standard(root))
        _nodes.first().displayName = QStringLiteral("Objects");
    if (!standard(root))
        _nodes.first().parents.append(NodeSet::Reference{"i=35", "i=85"});
    connect(_client, &QOpcUaClient::namespaceArrayUpdated, this, [this](const QStringList &uris) {
        if (_position < 0 && !_done) {
            _uris = uris;
            next();
        }
    });
    _timer.start();
    if (!_client->updateNamespaceArray())
        fail(tr("Could not read the namespace table."));
}

///
/// \brief Releases each request before advancing to avoid mixing late replies.
///
void NodeSetCrawler::releaseNode()
{
    _timer.stop();
    if (_current) {
        _current->disconnect(this);
        _current->deleteLater();
        _current = nullptr;
    }
}

///
/// \brief Ends the job without replacing an existing file.
///
void NodeSetCrawler::fail(const QString &error)
{
    if (_done)
        return;
    _done = true;
    releaseNode();
    emit finished(error, 0, 0);
}

///
/// \brief Uses the snapshot as a queue, retaining one entry per local NodeId.
///
void NodeSetCrawler::enqueue(const QString &id, Kind kind, const QString &type)
{
    if (_positions.contains(id))
        return;
    NodeSet::Node node;
    node.id = id;
    node.kind = kind;
    node.typeDefinition = type;
    _positions.insert(id, _nodes.size());
    _nodes.append(node);
    if (_counting && !standard(id))
        ++_total;
}

///
/// \brief Resolves dependencies without walking unrelated subtypes.
///
void NodeSetCrawler::addDataType(const QString &id)
{
    if (_options.dataTypes && !standard(id))
        enqueue(id, Kind::DataType);
}

///
/// \brief Keeps additional parents even if their target was already scheduled.
///
void NodeSetCrawler::addChild(const QOpcUaReferenceDescription &ref)
{
    const QString id = ref.targetNodeId().nodeId();
    const Kind kind = ref.nodeClass();
    if (id.isEmpty() || ref.targetNodeId().serverIndex() || id == _options.rootId
        || (kind != Kind::Object && kind != Kind::Variable && kind != Kind::Method))
        return;
    const QString parent = _nodes.at(_position).id;
    if (standard(id) && (_options.skipServer || !standard(parent)
                         || (_position == 0 && id != "ns=0;i=2253")))
        return;
    enqueue(id, kind, ref.typeDefinition().nodeId());
    auto &child = _nodes[_positions.value(id)];
    child.name = ref.browseName();
    child.displayName = ref.displayName().text();
    QString relation = ref.refTypeId();
    if (!standard(relation)) {
        relation = "i=47";
        ++_simplified;
    }
    child.parents.append(NodeSet::Reference{relation, parent});
}

///
/// \brief Samples the current path without moving the export target as type dependencies appear.
///
void NodeSetCrawler::reportProgress()
{
    const bool lastInstance = !_counting && _processed + 1 == _total;
    if (!lastInstance && _lastProgress.isValid() && _lastProgress.elapsed() < 200)
        return;
    _lastProgress.start();
    if (_counting)
        emit progress(_total, 0, currentPath());
    else if (_processed < _total)
        emit progress(_processed, _total, currentPath());
}

///
/// \brief Reserves completion for the successful atomic commit.
///
void NodeSetCrawler::save()
{
    _done = true;
    _nodes.removeIf([](const NodeSet::Node &node) { return standard(node.id); });
    const QString error = NodeSet::save(_path, _uris, _nodes, _omitted);
    if (error.isEmpty())
        emit progress(_total, _total, {});
    emit finished(error, _omitted, _simplified);
}

///
/// \brief Browses the hierarchy once, then reuses the same queue for attribute reads.
///
void NodeSetCrawler::next()
{
    releaseNode();
    ++_position;
    if (_counting && _position == _nodes.size()) {
        _counting = false;
        _position = 0;
        _lastProgress.invalidate();
    }
    if (!_counting) {
        while (_position < _nodes.size() && standard(_nodes.at(_position).id))
            ++_position;
        if (_position == _nodes.size())
            return save();
    }
    reportProgress();
    const QString id = _nodes.at(_position).id;
    _current = _client ? _client->node(id) : nullptr;
    if (!_current)
        return fail(tr("Cannot open node %1.").arg(id));
    _current->setParent(this);
    _browseRetries = 0;
    connect(_current, &QOpcUaNode::browseFinished, this, &NodeSetCrawler::browseReady);
    if (_counting)
        return browse();
    connect(_current, &QOpcUaNode::attributeRead, this, &NodeSetCrawler::attributesReady);
    if (_position == 0)
        return browse();
    read();
}

///
/// \brief Reissues the current browse without advancing the export queue.
///
void NodeSetCrawler::browse()
{
    if (_done || !_current)
        return;
    _timer.start();
    bool sent;
    if (_counting) {
        sent = _current->browseChildren();
    } else if (_nodes.at(_position).kind == Kind::DataType) {
        QOpcUaBrowseRequest request;
        request.setReferenceTypeId(QOpcUa::ReferenceTypeId::HasSubtype);
        request.setBrowseDirection(QOpcUaBrowseRequest::BrowseDirection::Inverse);
        sent = _current->browse(request);
    } else {
        sent = _current->browseChildren(QOpcUa::ReferenceTypeId::HasTypeDefinition);
    }
    if (!sent)
        fail(tr("Cannot browse node %1.").arg(_nodes.at(_position).id));
}

///
/// \brief Avoids reading live values unless the user opted in.
///
void NodeSetCrawler::read()
{
    const auto &node = _nodes.at(_position);
    auto attrs = Attr::NodeClass | Attr::BrowseName | Attr::DisplayName | Attr::Description;
    if (node.kind == Kind::Variable) {
        attrs |= Attr::DataType | Attr::ValueRank | Attr::ArrayDimensions | Attr::AccessLevel;
        if (_options.values || signature(node))
            attrs |= Attr::Value;
    } else if (node.kind == Kind::DataType) {
        attrs |= Attr::DataTypeDefinition;
    }
    _timer.start();
    if (!_current->readAttributes(attrs))
        fail(tr("Cannot read node %1.").arg(node.id));
}

///
/// \brief Retains readable attributes even when the value itself is unavailable.
///
void NodeSetCrawler::readVariable(NodeSet::Node &node)
{
    node.dataType = _current->attribute(Attr::DataType).toString();
    node.rank = _current->attribute(Attr::ValueRank).toInt();
    node.access = _current->attribute(Attr::AccessLevel).toInt();
    const auto dimensions = _current->attribute(Attr::ArrayDimensions);
    for (const auto &size : dimensions.toList())
        node.dimensions.append(size.toString());
    if (node.dimensions.isEmpty() && dimensions.canConvert<uint>())
        node.dimensions.append(dimensions.toString());
    if (!_options.dataTypes && !standard(node.dataType)) {
        node.dataType = "i=24";
        ++_simplified;
    }
    const bool arguments = signature(node) && QOpcUa::nodeIdEquals(node.dataType, "ns=0;i=296");
    if (_options.values || arguments) {
        node.value = _current->valueAttribute();
        if (!node.value.isValid())
            ++_omitted;
    }
}

///
/// \brief Reads a selected root's class before requesting its class-specific attributes.
///
void NodeSetCrawler::attributesReady()
{
    auto &node = _nodes[_position];
    const auto kind = static_cast<Kind>(_current->attribute(Attr::NodeClass).toInt());
    node.name = _current->attribute(Attr::BrowseName).value<QOpcUaQualifiedName>();
    if (kind == Kind::Undefined || node.name.name().isEmpty())
        return fail(tr("Cannot read node %1.").arg(node.id));
    if (node.kind == Kind::Undefined && kind == Kind::Variable) {
        node.kind = kind;
        return read();
    }
    node.kind = kind;
    node.displayName = _current->attribute(Attr::DisplayName).value<QOpcUaLocalizedText>().text();
    node.description = _current->attribute(Attr::Description).value<QOpcUaLocalizedText>().text();
    if (kind == Kind::Variable) {
        readVariable(node);
        if (node.dataType.isEmpty())
            return fail(tr("Cannot read node %1.").arg(node.id));
    }
    if ((kind == Kind::Object || kind == Kind::Variable) && !standard(node.typeDefinition)) {
        ++_simplified;
        node.typeDefinition.clear();
    }
    if (kind == Kind::DataType) {
        node.definition = _current->attribute(Attr::DataTypeDefinition);
        return browse();
    }
    const QVariant arguments = signature(node) ? node.value : QVariant();
    addDataType(node.dataType);
    if (arguments.isValid()) {
        const auto args = arguments.typeId() == QMetaType::QVariantList
            ? arguments.toList() : QVariantList{arguments};
        for (const auto &arg : args)
            addDataType(arg.value<QOpcUaArgument>().dataTypeId());
    }
    ++_processed;
    next();
}

///
/// \brief Only hierarchy discovery contributes to the count; type definitions are export metadata.
///
void NodeSetCrawler::browseReady(const QList<QOpcUaReferenceDescription> &refs, QOpcUa::UaStatusCode status)
{
    const auto node = _nodes.at(_position);
    if (!QOpcUa::isSuccessStatus(status)) {
        using Code = QOpcUa::UaStatusCode;
        const bool transient = status == Code::BadTooManyOperations || status == Code::BadTimeout
            || status == Code::BadRequestTimeout || status == Code::BadResourceUnavailable
            || status == Code::BadWouldBlock;
        if (transient && _browseRetries < 2 && _client && _client->state() == QOpcUaClient::Connected) {
            _timer.stop();
            const int delay = _browseRetries++ == 0 ? 250 : 1000;
            QTimer::singleShot(delay, this, &NodeSetCrawler::browse);
            return;
        }
        return fail(tr("Cannot browse node %1.").arg(node.id) + " " + QOpcUa::statusToString(status));
    }
    if (_counting) {
        for (const auto &ref : refs)
            addChild(ref);
        if (_position + 1 == _nodes.size())
            emit progress(_total, 0, currentPath());
    } else if (node.kind != Kind::DataType) {
        if (!refs.isEmpty())
            _nodes.first().typeDefinition = refs.first().targetNodeId().nodeId();
        return read();
    } else {
        if (refs.isEmpty())
            return fail(tr("Missing base type for %1.").arg(node.id));
        const QString base = refs.first().targetNodeId().nodeId();
        _nodes[_position].parents.append(NodeSet::Reference{"i=45", base});
        addDataType(base);
        const auto definition = node.definition.value<QOpcUaStructureDefinition>();
        for (const auto &field : definition.fields())
            addDataType(field.dataType());
    }
    next();
}

///
/// \brief Follows the first discovery path without retaining a full string for every node.
///
QString NodeSetCrawler::currentPath() const
{
    QStringList parts;
    int index = _position;
    while (index >= 0) {
        const auto &node = _nodes.at(index);
        if (index == 0 && !_options.rootPath.isEmpty()) {
            parts.prepend(_options.rootPath);
            break;
        }
        parts.prepend(node.displayName.isEmpty() ? node.name.name() : node.displayName);
        if (node.parents.isEmpty() || node.kind == Kind::DataType)
            break;
        const int parent = _positions.value(node.parents.first().target, -1);
        if (parent >= index)
            break;
        index = parent;
    }
    return parts.join('/');
}

#include "moc_nodesetcrawler.cpp"
