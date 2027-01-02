// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file qtchartsview.h
/// \brief Declares the Qt Charts implementation of the chart view interface.
///
/// This is one of the few files permitted to depend on Qt Charts. The rest of
/// the application sees only IChartView.
///

#pragma once

#include <QHash>
#include <QPointF>
#include <QPointer>
#include <QSet>

#include "ichartview.h"

class QChart;
class QChartView;
class QLineSeries;
class QValueAxis;
class QCategoryAxis;
class QGraphicsEllipseItem;
class QTimer;
class ChartCallout;
class ChartHoverFilter;
class QDateTime;

///
/// \brief Renders trend series with Qt Charts behind the IChartView API.
///
class QtChartsView : public IChartView
{
public:
    ///
    /// \brief Builds the chart, its view widget, and the time/value axes.
    /// \param parent Parent for the view widget; may be nullptr.
    ///
    explicit QtChartsView(QWidget *parent = nullptr);

    ///
    /// \brief Detaches hover tracking before the parent widget destroys the embedded chart view.
    ///
    ~QtChartsView() override;

    QWidget *widget() override;
    void addSeries(const ChartSeriesId &id, const QString &name, const QColor &color) override;
    void removeSeries(const ChartSeriesId &id) override;
    void clearSeries(const ChartSeriesId &id) override;
    void clearAll() override;
    void appendPoint(const ChartSeriesId &id, qreal xMsEpoch, qreal y,
                     const QString &status) override;

    ///
    /// \brief Extends a series from its last sample to a later X position.
    /// \param id Target series.
    /// \param xMsEpoch New trailing X position in milliseconds since the epoch.
    ///
    void extendSeriesTo(const ChartSeriesId &id, qreal xMsEpoch) override;
    void setPoints(const ChartSeriesId &id, const QVector<ChartPoint> &points) override;
    ///
    /// \brief Selects UTC or local time for axis labels and point tooltips.
    ///
    void setUtcDisplay(bool utc) override;
    void setTimeWindow(qreal startMsEpoch, qreal endMsEpoch) override;
    ChartRange timeWindow() const override;
    ChartRange valueRange() const override;
    void setValueRange(const ChartRange &range) override;
    bool valueAt(const QPoint &globalPos, QPointF *value) const override;
    bool valueDelta(const QPoint &pixels, QPointF *delta) const override;
    void autoScaleY() override;
    void fit() override;
    void setLegendVisible(bool visible) override;
    void setGridVisible(bool visible) override;
    void setSmoothLines(bool smooth) override;
    void setPointsVisible(bool visible) override;
    void setHoverValueVisible(bool visible) override;
    void setSeriesVisible(const ChartSeriesId &id, bool visible) override;
    void setSeriesColor(const ChartSeriesId &id, const QColor &color) override;
    void setSeriesName(const ChartSeriesId &id, const QString &name) override;
    void setTheme(const ChartTheme &theme) override;
    QImage renderToImage(const QSize &size) override;

private:
    friend class ChartHoverFilter;

    QColor nextPaletteColor();
    void updateHover(const QPoint &viewportPos);
    void showCallout(QLineSeries *series, const ChartSeriesId &id, int statusIndex,
                     const QPointF &value, const QPointF &itemPos);
    void refreshCallout();
    void scheduleHideCallout();
    void hideCallout();
    void styleLegendMarkers();
    void updateTimeLabels();
    QDateTime displayTime(qint64 epochMs) const;

    QChartView *_view = nullptr;
    QChart *_chart = nullptr;
    QValueAxis *_axisY = nullptr;
    QCategoryAxis *_axisX = nullptr;
    bool _utcDisplay = false;
    QHash<ChartSeriesId, QLineSeries *> _series;
    QHash<ChartSeriesId, QVector<QString>> _statuses;
    QSet<ChartSeriesId> _extendedSeries;
    ChartCallout *_callout = nullptr;
    QPointer<ChartHoverFilter> _hoverFilter;
    QPointer<QTimer> _hideTimer;
    QGraphicsEllipseItem *_marker = nullptr;
    ChartSeriesId _hoveredSeries;
    QPointF _hoveredValue;
    int _hoveredStatusIndex = -1;
    ChartTheme _theme;
    int _paletteIndex = 0;
    bool _hoverValueVisible = true;
    bool _pointsVisible = false;
};
