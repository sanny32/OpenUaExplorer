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
    /// \brief Binds an export job to a client and waits for reconnection after drops.
    /// \param client OPC UA client providing the session.
    /// \param timeoutMs Per-request timeout in milliseconds.
    /// \param parent Owning QObject.
    /// \param reconnectWaitMs Maximum time in milliseconds to wait for reconnection after disconnect.
    ///
    NodeSetCrawler(QOpcUaClient *client, int timeoutMs, QObject *parent,
                   int reconnectWaitMs = 60000);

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

    ///
    /// \brief Reports whether the export is paused waiting for the client to reconnect.
    ///
    void waitingForReconnect(bool waiting);

    void finished(const QString &error, int omitted, int simplified);

private:
    enum class Step { Namespaces, Browse, Read };

    void fail(const QString &error);
    void onTimeout();
    void onReconnectTimeout();
    void onClientDisconnected();
    void onClientDestroyed();
    void onNamespacesReady(const QStringList &uris);
    void requestNamespaces();
    void pauseForReconnect();
    void resumeAfterReconnect();
    bool openCurrent();
    void next();
    void reportProgress();
    void save();
    void read();
    void attributesReady();
    void browse();
    void browseReady(const QList<QOpcUaReferenceDescription> &refs, QOpcUa::UaStatusCode status);
    bool scheduleRetry(QOpcUa::UaStatusCode status, void (NodeSetCrawler::*step)());
    void enqueue(const QString &id, QOpcUa::NodeClass kind, const QString &type = {});
    void addChild(const QOpcUaReferenceDescription &ref);
    void addDataType(const QString &id);
    void readVariable(NodeSet::Node &node);
    void releaseNode();
    QString currentPath() const;

    QPointer<QOpcUaClient> _client;
    QPointer<QOpcUaNode> _current;
    QTimer _timer;
    QTimer _retryTimer;
    QTimer _reconnectTimer;
    QElapsedTimer _lastProgress;
    QString _path;
    NodeSet::Options _options;
    QStringList _uris;
    QList<NodeSet::Node> _nodes;
    QHash<QString, int> _positions;
    Step _step = Step::Namespaces;
    int _position = -1;
    int _retries = 0;
    int _total = 0;
    int _processed = 0;
    bool _counting = true;
    bool _waitingForReconnect = false;
    int _omitted = 0;
    int _simplified = 0;
    bool _done = false;
};
