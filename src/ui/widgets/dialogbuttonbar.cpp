// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file dialogbuttonbar.cpp
/// \brief Implements the full-width bottom action bar shared by application dialogs.
///

#include <QEvent>
#include <QHBoxLayout>
#include <QPainter>
#include <QPaintEvent>
#include <QPalette>

#include "dialogbuttonbar.h"

///
/// \brief Constructs the button bar with window chrome fill and fixed vertical policy.
/// \param parent Parent widget.
///
DialogButtonBar::DialogButtonBar(QWidget *parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
}

///
/// \brief Returns the horizontal layout inside the bar, creating one when absent.
/// \return Horizontal layout configured with the default bar margins and spacing.
///
QHBoxLayout *DialogButtonBar::contentLayout()
{
    if (auto *box = qobject_cast<QHBoxLayout *>(layout())) {
        applyDefaultLayout();
        return box;
    }

    auto *box = new QHBoxLayout(this);
    applyDefaultLayout();
    return box;
}

///
/// \brief Applies the default margins and spacing to the bar's layout, creating one when absent.
///
void DialogButtonBar::applyDefaultLayout()
{
    QLayout *barLayout = layout();
    if (!barLayout)
        barLayout = new QHBoxLayout(this);

    barLayout->setContentsMargins(defaultMargins);
    barLayout->setSpacing(defaultSpacing);
    _configuredLayout = barLayout;
}

///
/// \brief Returns the bar's fill colour derived from the active window palette.
/// \return Slightly darker shade of QPalette::Window for visual separation from dialog content.
///
QColor DialogButtonBar::backgroundColor() const
{
    const QColor window = palette().color(QPalette::Window);
    const QColor shaded = window.lightness() < 128 ? window.darker(118) : window.darker(104);
    return QColor::fromRgb(shaded.rgb());
}

///
/// \brief Configures a layout attached by Designer on its first polish or layout request.
/// \param event Event being handled.
/// \return Result from the base QWidget implementation.
///
bool DialogButtonBar::event(QEvent *event)
{
    if ((event->type() == QEvent::LayoutRequest || event->type() == QEvent::Polish)
        && layout() && layout() != _configuredLayout) {
        applyDefaultLayout();
    }
    return QWidget::event(event);
}

///
/// \brief Paints the recessed bar background and 1px top separator.
/// \param event Paint event being handled.
///
void DialogButtonBar::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    QPainter painter(this);
    painter.fillRect(rect(), backgroundColor());
    painter.fillRect(0, 0, width(), 1, palette().color(QPalette::Mid));
}

#include "moc_dialogbuttonbar.cpp"
