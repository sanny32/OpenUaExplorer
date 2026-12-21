// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file nodesetcrawler.h
/// \brief Session-bound NodeSet export job.
///

#pragma once

#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>

#include "nodesetexporter.h"

class QOpcUaClient;

class NodeSetCrawler : public QObject
{
    Q_OBJECT
public:
    ///
    /// \brief Binds a single export to the original client session.
    ///
    NodeSetCrawler(QOpcUaClient *client, int timeoutMs, QObject *parent);

    ///
    /// \brief Reads the selected hierarchy and saves it only after a complete crawl.
    ///
    void start(const NodeSet::Options &options, const QString &path);

signals:
    ///
    /// \brief Reports nodes found during discovery, then completed nodes against a fixed total.
    /// \param total Zero while counting the selected hierarchy.
    ///
    void progress(int processed, int total, const QString &path);
    void finished(const QString &error, int omitted, int simplified);

private:
    void fail(const QString &error);
    void next();
    void reportProgress();
    void save();
    void read();
    void attributesReady();
    void rootTypeReady(const QList<QOpcUaReferenceDescription> &refs, QOpcUa::UaStatusCode status);
    void browseReady(const QList<QOpcUaReferenceDescription> &refs, QOpcUa::UaStatusCode status);
    void enqueue(const QString &id, QOpcUa::NodeClass kind, const QString &type = {});
    void addChild(const QOpcUaReferenceDescription &ref);
    void addDataType(const QString &id);
    void readVariable(NodeSet::Node &node);
    void releaseNode();
    QString currentPath() const;

    QPointer<QOpcUaClient> _client;
    QPointer<QOpcUaNode> _current;
    QTimer _timer;
    QElapsedTimer _lastProgress;
    QString _path;
    NodeSet::Options _options;
    QStringList _uris;
    QList<NodeSet::Node> _nodes;
    QHash<QString, int> _positions;
    int _position = -1;
    int _total = 0;
    int _processed = 0;
    bool _counting = true;
    int _omitted = 0;
    int _simplified = 0;
    bool _done = false;
};
