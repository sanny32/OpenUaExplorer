// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file dataaccessmodule.h
/// \brief Declares the module that exposes the data-access and monitoring API.
///

#pragma once

#include <QDateTime>
#include <QHash>
#include <QSet>
#include <QStringList>

#include "opcua/opcuatypes.h"
#include "servicemodule.h"

class OpcUaBackend;

///
/// \brief Provides the data-access API: read values and manage monitoring.
///
/// subscribe() and subscribeFor() are the single logged choke point for monitoring,
/// coalescing overlapping requests from Data Access, Trends, and Node Monitor windows
/// so removing a node from one view never cancels another view's subscription.
/// Streamed value updates that arrive through valuesReady() are intentionally not logged.
///
class DataAccessModule : public ServiceModule
{
    Q_OBJECT

public:
    ///
    /// \brief Constructs the data access module.
    /// \param parent Owning QObject.
    ///
    explicit DataAccessModule(QObject *parent = nullptr);

    QString name() const override;
    const QLoggingCategory &logCategory() const override;
    void initialize(ServiceContext &context) override;

    ///
    /// \brief Enables monitoring for a node on behalf of a specific subscriber.
    /// \param subscriber Owning consumer (e.g. DataAccessWidget, TrendPanelWidget, or dialog).
    /// \param nodeId Node to monitor.
    /// \param publishingInterval Publishing interval in milliseconds.
    ///
    void subscribeFor(const QObject *subscriber, const QString &nodeId,
                      double publishingInterval = 1000.0);

    ///
    /// \brief Releases a subscriber's monitoring request, stopping backend monitoring when none remain.
    /// \param subscriber Owning consumer that previously called subscribeFor().
    /// \param nodeId Node to stop monitoring.
    ///
    void unsubscribeFor(const QObject *subscriber, const QString &nodeId);

    ///
    /// \brief Reports whether any subscriber currently monitors a node.
    /// \param nodeId Node to query.
    /// \return True when at least one subscriber holds a monitoring request for the node.
    ///
    bool isSubscribed(const QString &nodeId) const;

    ///
    /// \brief Reports whether a specific subscriber currently monitors a node.
    /// \param subscriber Consumer to query.
    /// \param nodeId Node to query.
    /// \return True when the subscriber holds a monitoring request for the node.
    ///
    bool isSubscribedFor(const QObject *subscriber, const QString &nodeId) const;

    ///
    /// \brief Drops all cached subscriber bookkeeping without issuing backend unsubscribes.
    ///
    void clearSubscriptions();

public slots:
    ///
    /// \brief Reads the values of several nodes.
    /// \param nodeIds Nodes to read.
    ///
    void read(const QStringList &nodeIds);

    ///
    /// \brief Reads the raw history of a single node's Value over a time range.
    /// \param nodeId Node whose history is read.
    /// \param start Inclusive range start.
    /// \param end Inclusive range end.
    /// \param maxValues Maximum samples to return, or 0 for no limit.
    ///
    void readHistory(const QString &nodeId, const QDateTime &start, const QDateTime &end,
                     quint32 maxValues);

    ///
    /// \brief Enables monitoring for a node, keyed by the signal sender when invoked via slot.
    /// \param nodeId Node to monitor.
    /// \param publishingInterval Publishing interval in milliseconds.
    ///
    void subscribe(const QString &nodeId, double publishingInterval = 1000.0);

    ///
    /// \brief Disables monitoring for a node, keyed by the signal sender when invoked via slot.
    /// \param nodeId Node to stop monitoring.
    ///
    void unsubscribe(const QString &nodeId);

signals:
    ///
    /// \brief Emitted when read or monitored values arrive.
    /// \param values Latest values.
    /// \param error Read error, empty on success.
    ///
    void valuesReady(QVector<OpcUaDataValue> values, QString error);

    ///
    /// \brief Emitted when a raw history read finishes.
    /// \param nodeId Node whose history was read.
    /// \param values History samples in time order.
    /// \param error Read error, empty on success.
    ///
    void historyReady(QString nodeId, QVector<OpcUaHistoryValue> values, QString error);

    ///
    /// \brief Emitted when a monitoring request finishes.
    /// \param nodeId Affected node.
    /// \param subscribed True for subscribe and false for unsubscribe.
    /// \param success Whether the request succeeded.
    /// \param error Error description, empty on success.
    ///
    void monitoringFinished(QString nodeId, bool subscribed, bool success, QString error);

    ///
    /// \brief Emitted with the monitoring parameters the server actually granted.
    /// \param nodeId Monitored node.
    /// \param publishingInterval Publishing interval granted by the server, in milliseconds.
    /// \param samplingInterval Sampling interval granted by the server, in milliseconds.
    ///
    void monitoringIntervalRevised(QString nodeId, double publishingInterval,
                                   double samplingInterval);

private:
    struct RevisedInterval
    {
        double publishingInterval = 0.0;
        double samplingInterval = 0.0;
    };

    void trackSubscriber(const QObject *subscriber);
    void releaseSubscriber(const QObject *subscriber);
    void reconcileNodes(const QStringList &nodeIds);
    void handleValuesReady(const QVector<OpcUaDataValue> &values, const QString &error);
    void handleHistoryReady(const QString &nodeId, const QVector<OpcUaHistoryValue> &values,
                            const QString &error);
    void handleMonitoringFinished(const QString &nodeId, bool subscribed,
                                  bool success, const QString &error);
    void handleMonitoringIntervalRevised(const QString &nodeId, double publishingInterval,
                                         double samplingInterval);
    void handleBackendStateChanged(OpcUaConnectionState state);

    OpcUaBackend *_backend = nullptr;
    QHash<QString, QHash<const QObject *, double>> _nodeSubscribers;
    QHash<QString, double> _requestedIntervals;
    QSet<QString> _activeNodes;
    QHash<QString, RevisedInterval> _revisedIntervals;
    QSet<const QObject *> _trackedSubscribers;
};
