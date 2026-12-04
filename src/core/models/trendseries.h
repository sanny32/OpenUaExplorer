// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file trendseries.h
/// \brief Declares a numeric trend series backing one charted node.
///

#pragma once

#include <QColor>
#include <QElapsedTimer>
#include <QPointF>
#include <QString>
#include <QVector>

#include "opcua/opcuatypes.h"

///
/// \brief Chooses which identifier names a series in the legend and hover plaque.
///
enum class TrendLabelMode {
    DisplayName, ///< Prefer the human-readable display name.
    NodeId,      ///< Use the raw NodeId.
    Path         ///< Prefer the full node path.
};

///
/// \brief Holds the buffered numeric samples for one charted OPC UA node.
///
/// Points store the source timestamp as milliseconds since the Unix epoch (UTC)
/// in x and the coerced numeric value in y, independent of any charting backend.
/// Non-numeric values are rejected so only plottable nodes form a series.
///
class TrendSeries
{
public:
    ///
    /// \brief Constructs an empty, unnamed series.
    ///
    TrendSeries() = default;

    ///
    /// \brief Constructs a series for a node.
    /// \param nodeId Node NodeId (series identity).
    /// \param displayName Human-readable node name.
    /// \param displayPath Human-readable node path.
    ///
    TrendSeries(QString nodeId, QString displayName, QString displayPath);

    ///
    /// \brief Returns the NodeId identifying this series.
    /// \return Node NodeId.
    ///
    QString nodeId() const;

    ///
    /// \brief Returns the human-readable node name captured for this series.
    /// \return Display name, possibly empty.
    ///
    QString displayName() const;

    ///
    /// \brief Returns the human-readable node path captured for this series.
    /// \return Display path, possibly empty.
    ///
    QString displayPath() const;

    ///
    /// \brief Returns the legend label (path preferred over name, then NodeId).
    /// \return Display label.
    ///
    QString label() const;

    ///
    /// \brief Returns the legend label for the requested naming mode.
    /// \param mode Identifier to prefer when naming the series.
    /// \return Display label, falling back to another form and then the NodeId.
    ///
    QString seriesLabel(TrendLabelMode mode) const;

    ///
    /// \brief Returns the assigned line colour.
    /// \return Series colour, invalid until assigned.
    ///
    QColor color() const;

    ///
    /// \brief Assigns the line colour.
    /// \param color Colour to use.
    ///
    void setColor(const QColor &color);

    ///
    /// \brief Reports whether the series is drawn.
    /// \return True when visible.
    ///
    bool isVisible() const;

    ///
    /// \brief Sets whether the series is drawn.
    /// \param visible True to draw the series.
    ///
    void setVisible(bool visible);

    ///
    /// \brief Returns the buffered points (x = ms since epoch UTC, y = value).
    /// \return Points in insertion order.
    ///
    const QVector<QPointF> &points() const;

    ///
    /// \brief Advances the live window on the sample timeline when it leads the client clock.
    /// \param endMsEpoch Proposed right edge in milliseconds since the epoch.
    ///
    qint64 liveWindowEnd(qint64 endMsEpoch) const;

    /// \brief Returns the OPC UA status text aligned with points().
    /// \return Status strings in point order.
    ///
    const QVector<QString> &statuses() const;

    ///
    /// \brief Appends a streamed value if it is numeric, trimming to the cap.
    /// \param value Streamed data value.
    /// \return True when the value was numeric and appended.
    ///
    bool appendLive(const OpcUaDataValue &value);

    ///
    /// \brief Replaces the buffer with numeric history samples in time order.
    /// \param values History samples.
    ///
    void setHistory(const QVector<OpcUaHistoryValue> &values);

    ///
    /// \brief Backfills with history while keeping newer live points.
    /// \param values History samples in time order.
    ///
    /// Prepends the numeric history samples and re-appends any already buffered
    /// points newer than the latest sample, so live values that streamed in while
    /// the read was pending are preserved instead of being discarded.
    ///
    void backfillHistory(const QVector<OpcUaHistoryValue> &values);

    ///
    /// \brief Removes all buffered points.
    ///
    void clear();

    ///
    /// \brief Caps the number of retained points; older points are dropped.
    /// \param maxPoints Maximum points to keep (minimum 1).
    ///
    void setMaxPoints(int maxPoints);

    ///
    /// \brief Coerces an OPC UA value to a chartable number.
    /// \param value Value to coerce.
    /// \param out Destination for the numeric result.
    /// \return True for numeric and boolean values, false otherwise.
    ///
    static bool toNumeric(const QVariant &value, double *out);

    ///
    /// \brief Reports whether a browsed node may be charted as a series.
    /// \param node Browsed node carrying its NodeClass, DataType and ValueRank.
    /// \return True for scalar variable nodes of a numeric DataType.
    ///
    static bool isTrendable(const OpcUaNodeInfo &node);

    ///
    /// \brief Reports whether a read node may be charted as a series.
    /// \param details Node details carrying the NodeClass, DataType and ValueRank.
    /// \return True for scalar variable nodes of a numeric DataType.
    ///
    static bool isTrendable(const OpcUaNodeDetails &details);

private:
    void trim();

    QString _nodeId;
    QString _displayName;
    QString _displayPath;
    QColor _color;
    bool _visible = true;
    QVector<QPointF> _points;
    QVector<QString> _statuses;
    QElapsedTimer _liveElapsed;
    qint64 _liveAnchorMs = 0;
    int _maxPoints = 50000;
};
