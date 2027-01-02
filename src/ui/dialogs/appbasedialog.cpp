// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file appbasedialog.cpp
/// \brief Implements the themed base dialog.
///

#include <QEvent>
#include <QLayout>
#include <QShowEvent>
#include <QTimer>
#include <QGuiApplication>
#include <QStyleHints>

#include "appicons.h"
#include "appbasedialog.h"
#include "widgets/dialogbuttonbar.h"

#ifdef Q_OS_MAC
#include "macwindowbuttons.h"
#endif

///
/// \brief Constructs the dialog and keeps its window icon in sync with the colour scheme.
/// \param parent Parent widget.
///
AppBaseDialog::AppBaseDialog(QWidget *parent)
    : QDialog(parent)
{
    setFocusPolicy(Qt::ClickFocus);
    updateWindowIcon();

    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged,
            this, [this](Qt::ColorScheme) { updateWindowIcon(); });
}

///
/// \brief Separates the dialog content area from its full-width bottom action bar.
/// \param contentArea Body container above the action bar.
/// \param buttonBar Bottom action bar holding standard or custom controls.
///
void AppBaseDialog::setupButtonBar(QWidget *contentArea, DialogButtonBar *buttonBar)
{
    _contentArea = contentArea;
    _buttonBar = buttonBar;
    if (QLayout *root = layout()) {
        root->setContentsMargins(0, 0, 0, 0);
        root->setSpacing(0);
    }
    if (contentArea) {
        contentArea->setBackgroundRole(QPalette::Window);
        contentArea->setAutoFillBackground(true);
    }
    if (buttonBar)
        buttonBar->applyDefaultLayout();
}

///
/// \brief Clears accidental initial button-bar focus when the dialog activates for the first time.
/// \param event Event being handled.
/// \return Result from the base QDialog implementation.
///
bool AppBaseDialog::event(QEvent *event)
{
    const bool handled = QDialog::event(event);
    if (event->type() == QEvent::WindowActivate && !_initialActivationHandled) {
        _initialActivationHandled = true;
        clearInitialButtonBarFocus();
    }
    return handled;
}

///
/// \brief Refreshes the window icon when the palette changes.
/// \param event Change event being handled.
///
void AppBaseDialog::changeEvent(QEvent *event)
{
    QDialog::changeEvent(event);

    if (event->type() == QEvent::PaletteChange
        || event->type() == QEvent::ApplicationPaletteChange) {
        updateWindowIcon();
    }
}

///
/// \brief Refreshes the window icon as the dialog is shown.
/// \param event Show event being handled.
///
void AppBaseDialog::showEvent(QShowEvent *event)
{
    _initialActivationHandled = false;
    QDialog::showEvent(event);
    updateWindowIcon();
    clearInitialButtonBarFocus();
    QTimer::singleShot(0, this, &AppBaseDialog::clearInitialButtonBarFocus);

#ifdef Q_OS_MAC
    MacWindowButtons::hideMinimizeAndZoomButtons(this);
#endif
}

///
/// \brief Drops Qt's automatic initial focus on a bar button so dialogs open without a focus ring.
///
void AppBaseDialog::clearInitialButtonBarFocus()
{
    if (!_buttonBar)
        return;

    QWidget *focused = focusWidget();
    if ((focused && _buttonBar->isAncestorOf(focused))
        || (!focused && !hasTabFocusableContent())) {
        setFocus(Qt::OtherFocusReason);
    }
}

///
/// \brief Reports whether the content area contains any widget eligible for initial Tab focus.
/// \return True when an enabled, visible child inside contentArea accepts TabFocus.
///
bool AppBaseDialog::hasTabFocusableContent() const
{
    if (!_contentArea)
        return false;

    const QList<QWidget *> children = _contentArea->findChildren<QWidget *>();
    for (const QWidget *child : children) {
        if (child->isEnabled() && !child->isHidden()
            && (child->focusPolicy() & Qt::TabFocus)) {
            return true;
        }
    }
    return false;
}

///
/// \brief Sets the window icon to the themed application icon.
///
void AppBaseDialog::updateWindowIcon()
{
    setWindowIcon(AppIcons::application());
}

#include "moc_appbasedialog.cpp"
