// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file dialogbuttonbar.h
/// \brief Declares the full-width bottom action bar shared by application dialogs.
///

#pragma once

#include <QColor>
#include <QMargins>
#include <QWidget>

class QEvent;
class QHBoxLayout;
class QLayout;
class QPaintEvent;

///
/// \brief Full-width bottom action bar painted with the window chrome and a top divider.
///
/// Sits beneath a dialog's content area in a zero-margin root layout so the bar spans edge
/// to edge, keeps a fixed vertical size, and separates dialog actions from the form above.
///
class DialogButtonBar : public QWidget
{
    Q_OBJECT

public:
    /// \brief Standard inner padding around the bar's controls.
    static constexpr QMargins defaultMargins{20, 14, 20, 14};
    /// \brief Standard spacing between controls inside the bar.
    static constexpr int defaultSpacing = 10;

    ///
    /// \brief Constructs the button bar with window chrome fill and fixed vertical policy.
    /// \param parent Parent widget.
    ///
    explicit DialogButtonBar(QWidget *parent = nullptr);

    ///
    /// \brief Returns the horizontal layout inside the bar, creating one when absent.
    /// \return Horizontal layout configured with the default bar margins and spacing.
    ///
    QHBoxLayout *contentLayout();

    ///
    /// \brief Applies the default margins and spacing to the bar's layout, creating one when absent.
    ///
    void applyDefaultLayout();

    ///
    /// \brief Returns the bar's fill colour derived from the active window palette.
    /// \return Slightly darker shade of QPalette::Window for visual separation from dialog content.
    ///
    QColor backgroundColor() const;

protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    QLayout *_configuredLayout = nullptr;
};
