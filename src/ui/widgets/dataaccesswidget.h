// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file dataaccesswidget.h
/// \brief Declares the OPC UA data access tab widget.
///

#pragma once

#include <QModelIndex>
#include <QVector>
#include <QWidget>

#include "appsettings.h"
#include "models/subscriptionitem.h"
#include "opcua/opcuatypes.h"
#include "session/sessiondata.h"

class QMenu;

namespace Ui {
class DataAccessWidget;
}

class DataAccessFilterProxyModel;
class DataAccessModel;
class SubscriptionDelegate;
class ThemedAction;
class ValueCellDelegate;
struct DataAccessItem;

///
/// \brief Tab widget for browsing and monitoring data access items.
///
class DataAccessWidget : public QWidget
{
    Q_OBJECT

public:
    ///
    /// \brief Builds the widget and its data view.
    /// \param parent Parent widget.
    ///
    explicit DataAccessWidget(QWidget *parent = nullptr);

    ///
    /// \brief Destroys the widget and its generated UI.
    ///
    ~DataAccessWidget() override;

    ///
    /// \brief Adds or updates a node row.
    /// \param details Variable node details.
    ///
    void addNode(const OpcUaNodeDetails &details);

    ///
    /// \brief Applies a fresh attribute read to a listed row, adding no row of its own.
    /// \param details Variable node details.
    ///
    void refreshNode(const OpcUaNodeDetails &details);

    ///
    /// \brief Adds or updates a node row and assigns it to the Default subscription.
    /// \param details Variable node details.
    /// \param subscription Subscription to assign.
    ///
    void addNodeWithDefaultSubscription(
        const OpcUaNodeDetails &details,
        const SubscriptionItem &subscription = SubscriptionItem());

    ///
    /// \brief Adds placeholder rows for nodes whose attributes are still being read.
    /// \param nodes Browsed variable nodes to show.
    ///
    void addPendingNodes(const QVector<OpcUaNodeInfo> &nodes);

    ///
    /// \brief Replaces the table with saved nodes in their persisted order.
    /// \param nodes Saved nodes with their subscription and highlight preference.
    ///
    void restoreMonitoredNodes(const QVector<SessionNode> &nodes);

    ///
    /// \brief Clears the pending mark of a row once its request chain has finished.
    /// \param nodeId Node to update.
    ///
    void clearNodePending(const QString &nodeId);

    ///
    /// \brief Applies read results to the data rows.
    /// \param values Read results.
    ///
    void updateValues(const QVector<OpcUaDataValue> &values);

    ///
    /// \brief Updates the subscription shown for a data-access node.
    /// \param nodeId Affected node.
    /// \param subscribed Whether the node belongs to the default subscription.
    ///
    void setNodeSubscribed(const QString &nodeId, bool subscribed);

    ///
    /// \brief Shows the publishing interval the server granted for a monitored node.
    /// \param nodeId Affected node.
    /// \param publishingInterval Granted interval in milliseconds; 0 clears the shown value.
    ///
    void setNodeRevisedInterval(const QString &nodeId, double publishingInterval);

    ///
    /// \brief Assigns a subscription (or clears it) on every selected data row.
    /// \param subscriptionName Subscription to assign, or empty to unsubscribe.
    ///
    void applySubscriptionToSelection(const QString &subscriptionName);

    ///
    /// \brief Prompts for a new subscription and assigns it to the selected data rows.
    ///
    void promptSubscriptionForSelection();

    ///
    /// \brief Reports whether any data-access row is selected.
    /// \return True when at least one row is selected.
    ///
    bool hasSelection() const;

    ///
    /// \brief Removes every selected data-access node, cancelling monitoring for subscribed ones.
    ///
    void removeSelectedNodes();

    ///
    /// \brief Removes every data-access node, cancelling monitoring for subscribed nodes.
    ///
    void removeAllNodes();

    ///
    /// \brief Removes all data-access rows.
    ///
    void clear();

    ///
    /// \brief Keeps the listed nodes visible but inactive while the connection is gone.
    /// \param offline True while the server connection is gone.
    ///
    void setOffline(bool offline);

    ///
    /// \brief Reports whether the data-access table has any rows.
    /// \return True when at least one node is listed.
    ///
    bool hasData() const;

    ///
    /// \brief Prompts for a file and exports the data-access rows as CSV.
    ///
    void exportToCsv();

    ///
    /// \brief Returns the listed nodes with their subscription and highlight preference.
    /// \return Saved-node records in row order.
    ///
    QVector<SessionNode> monitoredNodes() const;

    ///
    /// \brief Persists the data view header state.
    /// \param settings Settings store to write to.
    ///
    void saveViewState(AppSettings &settings) const;

    ///
    /// \brief Restores the data view header state.
    /// \param settings Settings store to read from.
    ///
    void restoreViewState(AppSettings &settings);

public slots:
    ///
    /// \brief Applies the OPC UA timestamp display mode to the data-access table.
    /// \param mode Local time or UTC.
    ///
    void setTimestampMode(AppSettings::TimestampMode mode);

    ///
    /// \brief Sets whether rows highlight value changes unless overridden individually.
    /// \param enabled True to highlight value changes by default.
    ///
    void setHighlightValueChanges(bool enabled);

    ///
    /// \brief Sets how many array elements a value cell spells out before naming the array.
    /// \param elements Longest array still spelled out element by element.
    ///
    void setInlineArrayElements(int elements);

    ///
    /// \brief Replaces the known subscriptions and rebuilds the subscribe menu.
    /// \param subscriptions Current subscriptions.
    ///
    void setSubscriptions(const QVector<SubscriptionItem> &subscriptions);

    ///
    /// \brief Repoints data-access nodes from a renamed subscription to its new name.
    /// \param oldName Previous subscription name.
    /// \param newName New subscription name.
    ///
    void applySubscriptionRename(const QString &oldName, const QString &newName);

    ///
    /// \brief Re-establishes monitoring at a new interval for a subscription's nodes.
    /// \param name Subscription whose interval changed.
    /// \param interval New publishing interval in milliseconds.
    ///
    void applySubscriptionInterval(const QString &name, double interval);

    ///
    /// \brief Unassigns and stops monitoring nodes of a removed subscription.
    /// \param name Subscription being removed.
    ///
    void applySubscriptionRemoval(const QString &name);

signals:
    ///
    /// \brief Emitted when the user asks to add the selected node.
    ///
    void addSelectedNodeRequested();

    ///
    /// \brief Requests a variable by NodeId independently of the address-space selection.
    ///
    void addByNodeIdRequested();

    ///
    /// \brief Emitted when an address-space node is dropped onto Data Access.
    /// \param nodeId Dropped OPC UA node.
    ///
    void nodeDropRequested(QString nodeId);

    ///
    /// \brief Emitted when an address-space folder is dropped onto Data Access.
    /// \param nodeId Dropped OPC UA container node whose variables should be added.
    ///
    void folderDropRequested(QString nodeId);

    ///
    /// \brief Emitted when the user requests a read of nodes.
    /// \param nodeIds Nodes to read.
    ///
    void readRequested(QStringList nodeIds);

    ///
    /// \brief Emitted when the user requests a value write.
    /// \param nodeId Target node.
    /// \param currentValue Current value to seed the editor.
    /// \param valueType OPC UA value type.
    /// \param dataTypeId DataType NodeId.
    /// \param writable Whether the user may write.
    /// \param enumEntries Named values of the DataType; empty unless it is an enumeration.
    ///
    void writeRequested(QString nodeId, QVariant currentValue, int valueType,
                        QString dataTypeId, bool writable, OpcUaEnumEntries enumEntries);

    ///
    /// \brief Emitted when a value should be written without asking the user first.
    /// \param nodeId Target node.
    /// \param value Value to write.
    /// \param valueType OPC UA value type.
    ///
    void valueWriteRequested(QString nodeId, QVariant value, int valueType);

    ///
    /// \brief Emitted when a node should be monitored at a subscription's publishing interval.
    /// \param nodeId Node to monitor.
    /// \param publishingInterval Publishing interval in milliseconds.
    ///
    void monitoringRequested(QString nodeId, double publishingInterval);

    ///
    /// \brief Emitted when monitoring for a node should be cancelled.
    /// \param nodeId Node to stop monitoring.
    ///
    void monitoringCancelled(QString nodeId);

    ///
    /// \brief Emitted when the user asks to create a new subscription from the Subscription column.
    /// \param name New subscription name.
    /// \param publishingInterval New subscription publishing interval in milliseconds.
    ///
    void subscriptionCreationRequested(QString name, double publishingInterval);

    ///
    /// \brief Emitted whenever the number of data-access rows changes.
    /// \param count Current data-access row count.
    ///
    void nodeCountChanged(int count);

    ///
    /// \brief Emitted whenever the data-access row selection changes.
    ///
    void selectionChanged();

    ///
    /// \brief Emitted when the user asks to reveal a data-access node in the address space.
    /// \param nodeId Node to reveal.
    ///
    void showInAddressSpaceRequested(QString nodeId);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void setupDataView();
    void updateNumberColumnWidth();
    void configureToolbar();
    void showDataContextMenu(const QPoint &pos);
    void showSelectedNodeInAddressSpace();
    void updateSelectionActions();
    void readSelectedNodes();
    void writeSelectedNode();
    bool canWriteSelection() const;
    void requestWrite(const DataAccessItem &item);
    void showValueCell(const QModelIndex &index);
    void handleValueDoubleClick(const QModelIndex &index);
    void toggleBooleanValue(const DataAccessItem &item);
    void writeEnumValue(const QModelIndex &index, int value);
    void confirmEnumWrite(const DataAccessItem &item, int value);
    void toggleHighlightForSelection(bool enabled);
    void rebuildSubscribeMenu();
    void populateSubscribeMenu(QMenu *menu);
    void promptNewSubscription(const QString &nodeId);
    QStringList subscriptionNames() const;
    QString restoredSubscriptionName(const QString &storedName) const;
    double intervalFor(const QString &name) const;
    SubscriptionItem defaultSubscription() const;
    QModelIndexList selectedDataRows() const;
    QModelIndexList selectedSettledRows() const;

    Ui::DataAccessWidget      *ui;
    DataAccessModel           *_dataModel;
    DataAccessFilterProxyModel *_filterProxy;
    SubscriptionDelegate      *_subscriptionDelegate = nullptr;
    ValueCellDelegate         *_valueDelegate = nullptr;
    ThemedAction              *_removeAction = nullptr;
    QVector<SubscriptionItem>  _subscriptions;
    bool                       _offline = false;
};
