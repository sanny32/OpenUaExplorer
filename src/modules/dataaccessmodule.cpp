// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file dataaccessmodule.cpp
/// \brief Implements the data-access read and monitoring API and logging.
///

#include "dataaccessmodule.h"

#include <QLoggingCategory>

#include "opcua/opcuabackend.h"
#include "servicecontext.h"

namespace {
Q_LOGGING_CATEGORY(lcDataAccess, "ouaexp.DataAccess")

///
/// \brief Returns the shortest requested publishing interval among active subscribers.
/// \param subscribers Map of subscriber objects to requested publishing intervals in ms.
/// \return Minimum publishing interval in milliseconds.
///
double fastestInterval(const QHash<const QObject *, double> &subscribers)
{
    double interval = subscribers.cbegin().value();
    for (auto it = subscribers.cbegin(); it != subscribers.cend(); ++it)
        interval = qMin(interval, it.value());
    return interval;
}
}

///
/// \brief Constructs the data access module.
/// \param parent Owning QObject.
///
DataAccessModule::DataAccessModule(QObject *parent)
    : ServiceModule(parent)
{
}

///
/// \brief Returns the module name shown in the startup log.
///
QString DataAccessModule::name() const
{
    return tr("Data Access Module");
}

///
/// \brief Returns the DataAccess logging category.
///
const QLoggingCategory &DataAccessModule::logCategory() const
{
    return lcDataAccess();
}

///
/// \brief Observes value reads and monitoring completions to republish and log them.
/// \param context Host context providing the backend.
///
void DataAccessModule::initialize(ServiceContext &context)
{
    _backend = context.backend();
    connect(_backend, &OpcUaBackend::dataValuesReady,
            this, &DataAccessModule::handleValuesReady);
    connect(_backend, &OpcUaBackend::historyDataReady,
            this, &DataAccessModule::handleHistoryReady);
    connect(_backend, &OpcUaBackend::monitoringFinished,
            this, &DataAccessModule::handleMonitoringFinished);
    connect(_backend, &OpcUaBackend::monitoringIntervalRevised,
            this, &DataAccessModule::handleMonitoringIntervalRevised);
    connect(_backend, &OpcUaBackend::stateChanged,
            this, &DataAccessModule::handleBackendStateChanged);
}

///
/// \brief Reads the values of several nodes.
/// \param nodeIds Nodes to read.
///
void DataAccessModule::read(const QStringList &nodeIds)
{
    _backend->readValues(nodeIds);
}

///
/// \brief Logs and starts a raw history read for a single node.
/// \param nodeId Node whose history is read.
/// \param start Inclusive range start.
/// \param end Inclusive range end.
/// \param maxValues Maximum samples to return, or 0 for no limit.
///
void DataAccessModule::readHistory(const QString &nodeId, const QDateTime &start,
                                   const QDateTime &end, quint32 maxValues)
{
    qCInfo(lcDataAccess).noquote()
        << tr("Reading raw history for node '%1' (%2 — %3, max=%4).")
               .arg(nodeId, start.toString(Qt::ISODate), end.toString(Qt::ISODate))
               .arg(maxValues);
    _backend->readHistoryRaw(nodeId, start, end, maxValues);
}

///
/// \brief Enables monitoring for a node on behalf of a specific subscriber.
/// \param subscriber Owning consumer (e.g. DataAccessWidget, TrendPanelWidget, or dialog).
/// \param nodeId Node to monitor.
/// \param publishingInterval Publishing interval in milliseconds.
///
void DataAccessModule::subscribeFor(const QObject *subscriber, const QString &nodeId,
                                    double publishingInterval)
{
    trackSubscriber(subscriber);

    QHash<const QObject *, double> &subscribers = _nodeSubscribers[nodeId];
    const bool hadSubscribers = !subscribers.isEmpty();
    const double previousInterval = hadSubscribers ? fastestInterval(subscribers) : 0.0;
    subscribers.insert(subscriber, publishingInterval);

    const double interval = fastestInterval(subscribers);
    if (!hadSubscribers || !qFuzzyCompare(interval, previousInterval)) {
        _requestedIntervals.insert(nodeId, interval);
        qCInfo(lcDataAccess).noquote()
            << tr("Creating monitored item for node '%1' (publishingInterval=%2 ms).")
                   .arg(nodeId).arg(interval);
        _backend->subscribe(nodeId, interval);
        return;
    }

    if (_activeNodes.contains(nodeId)) {
        emit monitoringFinished(nodeId, true, true, QString());
        if (const auto it = _revisedIntervals.constFind(nodeId); it != _revisedIntervals.cend())
            emit monitoringIntervalRevised(nodeId, it->publishingInterval, it->samplingInterval);
    }
}

///
/// \brief Releases a subscriber's monitoring request, stopping backend monitoring when none remain.
/// \param subscriber Owning consumer that previously called subscribeFor().
/// \param nodeId Node to stop monitoring.
///
void DataAccessModule::unsubscribeFor(const QObject *subscriber, const QString &nodeId)
{
    auto it = _nodeSubscribers.find(nodeId);
    if (it == _nodeSubscribers.end()) {
        qCInfo(lcDataAccess).noquote() << tr("Disabling monitoring for node '%1'.").arg(nodeId);
        _backend->unsubscribe(nodeId);
        return;
    }

    if (!it.value().contains(subscriber))
        return;

    const double previousInterval = fastestInterval(it.value());
    it.value().remove(subscriber);
    if (it.value().isEmpty()) {
        _nodeSubscribers.erase(it);
        _requestedIntervals.remove(nodeId);
        qCInfo(lcDataAccess).noquote() << tr("Disabling monitoring for node '%1'.").arg(nodeId);
        _backend->unsubscribe(nodeId);
        return;
    }

    const double interval = fastestInterval(it.value());
    if (!qFuzzyCompare(interval, previousInterval)) {
        _requestedIntervals.insert(nodeId, interval);
        qCInfo(lcDataAccess).noquote()
            << tr("Creating monitored item for node '%1' (publishingInterval=%2 ms).")
                   .arg(nodeId).arg(interval);
        _backend->subscribe(nodeId, interval);
    }
}

///
/// \brief Reports whether any subscriber currently monitors a node.
/// \param nodeId Node to query.
/// \return True when at least one subscriber holds a monitoring request for the node.
///
bool DataAccessModule::isSubscribed(const QString &nodeId) const
{
    const auto it = _nodeSubscribers.constFind(nodeId);
    return it != _nodeSubscribers.cend() && !it.value().isEmpty();
}

///
/// \brief Reports whether a specific subscriber currently monitors a node.
/// \param subscriber Consumer to query.
/// \param nodeId Node to query.
/// \return True when the subscriber holds a monitoring request for the node.
///
bool DataAccessModule::isSubscribedFor(const QObject *subscriber, const QString &nodeId) const
{
    const auto it = _nodeSubscribers.constFind(nodeId);
    return it != _nodeSubscribers.cend() && it.value().contains(subscriber);
}

///
/// \brief Drops all cached subscriber bookkeeping without issuing backend unsubscribes.
///
void DataAccessModule::clearSubscriptions()
{
    _nodeSubscribers.clear();
    _requestedIntervals.clear();
    _activeNodes.clear();
    _revisedIntervals.clear();
}

///
/// \brief Enables monitoring for a node, keyed by the signal sender when invoked via slot.
/// \param nodeId Node to monitor.
/// \param publishingInterval Publishing interval in milliseconds.
///
void DataAccessModule::subscribe(const QString &nodeId, double publishingInterval)
{
    subscribeFor(sender(), nodeId, publishingInterval);
}

///
/// \brief Disables monitoring for a node, keyed by the signal sender when invoked via slot.
/// \param nodeId Node to stop monitoring.
///
void DataAccessModule::unsubscribe(const QString &nodeId)
{
    unsubscribeFor(sender(), nodeId);
}

///
/// \brief Watches a subscriber's lifetime so destroyed consumers cannot leak active monitoring.
/// \param subscriber Consumer QObject, or nullptr for an anonymous caller.
///
void DataAccessModule::trackSubscriber(const QObject *subscriber)
{
    if (!subscriber || _trackedSubscribers.contains(subscriber))
        return;

    _trackedSubscribers.insert(subscriber);
    connect(subscriber, &QObject::destroyed, this,
            [this](QObject *destroyed) { releaseSubscriber(destroyed); });
}

///
/// \brief Releases every monitoring request still held by a destroyed subscriber.
/// \param subscriber Pointer key of the destroyed subscriber (never dereferenced).
///
void DataAccessModule::releaseSubscriber(const QObject *subscriber)
{
    _trackedSubscribers.remove(subscriber);
    QStringList affectedNodes;
    for (auto it = _nodeSubscribers.begin(); it != _nodeSubscribers.end(); ) {
        if (it.value().remove(subscriber) > 0)
            affectedNodes.append(it.key());
        if (it.value().isEmpty())
            it = _nodeSubscribers.erase(it);
        else
            ++it;
    }
    if (!affectedNodes.isEmpty()) {
        // Defer backend calls out of QObject::destroyed so sibling widgets are never re-entered mid-teardown.
        QMetaObject::invokeMethod(this, [this, affectedNodes]() {
            reconcileNodes(affectedNodes);
        }, Qt::QueuedConnection);
    }
}

///
/// \brief Reconciles backend monitoring state for nodes whose subscribers were destroyed.
/// \param nodeIds Node identifiers to reconcile against remaining subscribers.
///
void DataAccessModule::reconcileNodes(const QStringList &nodeIds)
{
    for (const QString &nodeId : nodeIds) {
        const auto it = _nodeSubscribers.constFind(nodeId);
        if (it == _nodeSubscribers.cend() || it.value().isEmpty()) {
            if (_requestedIntervals.remove(nodeId) > 0) {
                qCInfo(lcDataAccess).noquote()
                    << tr("Disabling monitoring for node '%1'.").arg(nodeId);
                _backend->unsubscribe(nodeId);
            }
            continue;
        }

        const double interval = fastestInterval(it.value());
        const auto reqIt = _requestedIntervals.constFind(nodeId);
        if (reqIt == _requestedIntervals.cend() || !qFuzzyCompare(reqIt.value(), interval)) {
            _requestedIntervals.insert(nodeId, interval);
            qCInfo(lcDataAccess).noquote()
                << tr("Creating monitored item for node '%1' (publishingInterval=%2 ms).")
                       .arg(nodeId).arg(interval);
            _backend->subscribe(nodeId, interval);
        }
    }
}

///
/// \brief Republishes read or monitored values without logging streamed updates.
/// \param values Latest values.
/// \param error Read error, empty on success.
///
void DataAccessModule::handleValuesReady(const QVector<OpcUaDataValue> &values, const QString &error)
{
    emit valuesReady(values, error);
}

///
/// \brief Logs and republishes the outcome of a raw history read.
/// \param nodeId Node whose history was read.
/// \param values History samples in time order.
/// \param error Read error, empty on success.
///
void DataAccessModule::handleHistoryReady(const QString &nodeId,
                                          const QVector<OpcUaHistoryValue> &values,
                                          const QString &error)
{
    if (error.isEmpty()) {
        qCInfo(lcDataAccess).noquote()
            << tr("History read for node '%1' returned %2 sample(s).").arg(nodeId).arg(values.size());
    } else {
        qCWarning(lcDataAccess).noquote()
            << tr("History read for node '%1' failed: %2").arg(nodeId, error);
    }
    emit historyReady(nodeId, values, error);
}

///
/// \brief Logs and republishes the outcome of a monitoring request.
/// \param nodeId Affected node.
/// \param subscribed True for subscribe and false for unsubscribe.
/// \param success Whether the request succeeded.
/// \param error Error description, empty on success.
///
void DataAccessModule::handleMonitoringFinished(const QString &nodeId, bool subscribed,
                                                bool success, const QString &error)
{
    if (subscribed) {
        if (success) {
            _activeNodes.insert(nodeId);
        } else {
            _nodeSubscribers.remove(nodeId);
            _requestedIntervals.remove(nodeId);
            _activeNodes.remove(nodeId);
            _revisedIntervals.remove(nodeId);
        }
    } else if (success) {
        _requestedIntervals.remove(nodeId);
        _activeNodes.remove(nodeId);
        _revisedIntervals.remove(nodeId);
    }

    if (success) {
        qCInfo(lcDataAccess).noquote()
            << (subscribed ? tr("Monitoring enabled for node '%1'.").arg(nodeId)
                           : tr("Monitoring disabled for node '%1'.").arg(nodeId));
    } else {
        qCWarning(lcDataAccess).noquote()
            << (subscribed ? tr("Failed to enable monitoring for node '%1': %2").arg(nodeId, error)
                           : tr("Failed to disable monitoring for node '%1': %2").arg(nodeId, error));
    }
    emit monitoringFinished(nodeId, subscribed, success, error);
}

///
/// \brief Caches and republishes the revised monitoring intervals granted by the server.
/// \param nodeId Monitored node.
/// \param publishingInterval Publishing interval granted by the server, in milliseconds.
/// \param samplingInterval Sampling interval granted by the server, in milliseconds.
///
void DataAccessModule::handleMonitoringIntervalRevised(const QString &nodeId,
                                                       double publishingInterval,
                                                       double samplingInterval)
{
    _revisedIntervals.insert(nodeId, {publishingInterval, samplingInterval});
    emit monitoringIntervalRevised(nodeId, publishingInterval, samplingInterval);
}

///
/// \brief Clears active subscriber bookkeeping when the backend disconnects.
/// \param state New OPC UA connection state.
///
void DataAccessModule::handleBackendStateChanged(OpcUaConnectionState state)
{
    if (state == OpcUaConnectionState::Disconnected)
        clearSubscriptions();
}

#include "moc_dataaccessmodule.cpp"
