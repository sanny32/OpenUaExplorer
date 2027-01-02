// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file maintoolbar.cpp
/// \brief Implements the main application toolbar.
///

#include <QAction>
#include <QEvent>
#include <QSize>
#include <QSizePolicy>
#include <QWidget>

#include <utility>

#include "maintoolbar.h"
#include "fixedgap.h"
#include "maintoolbutton.h"
#include "themedtoolbutton.h"

namespace {

///
/// \brief Reports whether a toolbar button hides its label in compact mode.
/// \param button Button to inspect.
/// \return True for Settings and Theme buttons.
///
bool isIconOnlyInCompact(const ThemedToolButton *button)
{
    const QAction *action = button ? button->defaultAction() : nullptr;
    if (!action)
        return false;
    const QString name = action->objectName();
    return name == QLatin1String("actionSettings") || name == QLatin1String("actionTheme");
}

} // namespace

///
/// \brief Constructs the toolbar.
/// \param parent Parent widget.
///
MainToolBar::MainToolBar(QWidget *parent)
    : QToolBar(parent)
{
    setMovable(false);
    setIconSize(QSize(24, 24));
    setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
}

///
/// \brief Rebuilds the toolbar from its Designer actions.
///
/// Actions become buttons in declaration order, except the one named
/// "actionFavorites", which is pulled out and right-aligned after the spacer.
///
void MainToolBar::setupFromDesignerActions()
{
    const QList<QAction *> designerActions = actions();
    clear();

    _equalWidthButtons.clear();
    QAction *favoritesAction = nullptr;
    for (QAction *action : designerActions) {
        if (action->objectName() == "actionFavorites") {
            favoritesAction = action;
        } else if (action->isSeparator()) {
            addSeparator();
        } else if (action->isVisible()) {
            _equalWidthButtons.append(addMainButton(action));
        }
    }

    QWidget *toolbarSpacer = new QWidget(this);
    toolbarSpacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    addWidget(toolbarSpacer);

    if (favoritesAction) {
        _favoritesButton = addMainButton(favoritesAction);
        _equalWidthButtons.append(_favoritesButton);
    }

    equalizeButtonWidths();
}

///
/// \brief Switches between horizontal and stacked icon and label layouts.
/// \param compact True for labels beside smaller icons.
///
void MainToolBar::setCompact(bool compact)
{
    setIconSize(compact ? QSize(20, 20) : QSize(24, 24));
    setToolButtonStyle(compact ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonTextUnderIcon);
    for (ThemedToolButton *button : std::as_const(_equalWidthButtons)) {
        const Qt::ToolButtonStyle style = compact && isIconOnlyInCompact(button)
            ? Qt::ToolButtonIconOnly
            : toolButtonStyle();
        button->setToolButtonStyle(style);
        button->setIconSize(iconSize());
        // Qlementine retains the minimum height from the initial button style.
        button->setMinimumHeight(0);
    }
    equalizeButtonWidths();
}

///
/// \brief Uses natural widths for inline labels and equal widths for stacked labels.
///
void MainToolBar::equalizeButtonWidths()
{
    if (toolButtonStyle() == Qt::ToolButtonTextBesideIcon) {
        for (ThemedToolButton *button : std::as_const(_equalWidthButtons)) {
            button->setMinimumWidth(0);
            button->setMaximumWidth(QWIDGETSIZE_MAX);
        }
        return;
    }

    constexpr int labelMargin = 6;

    int width = MainToolButton::minWidth;
    for (ThemedToolButton *button : std::as_const(_equalWidthButtons)) {
        const int labelWidth = button->fontMetrics().horizontalAdvance(button->text());
        width = qMax(width, labelWidth + labelMargin);
    }

    for (ThemedToolButton *button : std::as_const(_equalWidthButtons)) {
        button->setMinimumWidth(width);
        button->setMaximumWidth(width);
    }
}

///
/// \brief Re-equalises button widths when the language, font, or style changes.
/// \param event Change event being handled.
///
void MainToolBar::changeEvent(QEvent *event)
{
    QToolBar::changeEvent(event);

    switch (event->type()) {
    case QEvent::LanguageChange:
    case QEvent::FontChange:
    case QEvent::StyleChange:
        equalizeButtonWidths();
        break;
    default:
        break;
    }
}

///
/// \brief Gives access to the favourites button.
/// \return The favourites button.
///
ThemedToolButton *MainToolBar::favoritesButton() const
{
    return _favoritesButton;
}

///
/// \brief Adds a main toolbar button bound to an action.
/// \param action Action the button triggers.
/// \return The created button.
///
MainToolButton *MainToolBar::addMainButton(QAction *action)
{
    MainToolButton *button = new MainToolButton(action, this);
    addWidget(button);
    return button;
}

#include "moc_maintoolbar.cpp"
