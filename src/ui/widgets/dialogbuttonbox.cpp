// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file dialogbuttonbox.cpp
/// \brief Implements a dialog button box backed by ColoredPushButton instances.
///

#include <QCoreApplication>
#include <QEvent>

#include <utility>

#include "appcolors.h"
#include "coloredpushbutton.h"
#include "dialogbuttonbox.h"

namespace {

///
/// \brief Static description of a standard button: its role and untranslated text.
///
struct StandardButtonInfo {
    QDialogButtonBox::StandardButton button;
    QDialogButtonBox::ButtonRole role;
    const char *text;
};

///
/// \brief Standard buttons in their natural creation order.
///
/// Roles and texts mirror Qt's QPlatformDialogHelper defaults so the box behaves like
/// QDialogButtonBox. Texts are looked up in the "QPlatformTheme" translation context,
/// matching the strings QDialogButtonBox itself uses.
///
constexpr StandardButtonInfo kStandardButtons[] = {
    { QDialogButtonBox::Ok, QDialogButtonBox::AcceptRole, "OK" },
    { QDialogButtonBox::Save, QDialogButtonBox::AcceptRole, "Save" },
    { QDialogButtonBox::SaveAll, QDialogButtonBox::AcceptRole, "Save All" },
    { QDialogButtonBox::Open, QDialogButtonBox::AcceptRole, "Open" },
    { QDialogButtonBox::Yes, QDialogButtonBox::YesRole, "&Yes" },
    { QDialogButtonBox::YesToAll, QDialogButtonBox::YesRole, "Yes to &All" },
    { QDialogButtonBox::No, QDialogButtonBox::NoRole, "&No" },
    { QDialogButtonBox::NoToAll, QDialogButtonBox::NoRole, "N&o to All" },
    { QDialogButtonBox::Abort, QDialogButtonBox::RejectRole, "Abort" },
    { QDialogButtonBox::Retry, QDialogButtonBox::AcceptRole, "Retry" },
    { QDialogButtonBox::Ignore, QDialogButtonBox::AcceptRole, "Ignore" },
    { QDialogButtonBox::Close, QDialogButtonBox::RejectRole, "Close" },
    { QDialogButtonBox::Cancel, QDialogButtonBox::RejectRole, "Cancel" },
    { QDialogButtonBox::Discard, QDialogButtonBox::DestructiveRole, "Discard" },
    { QDialogButtonBox::Help, QDialogButtonBox::HelpRole, "Help" },
    { QDialogButtonBox::Apply, QDialogButtonBox::ApplyRole, "Apply" },
    { QDialogButtonBox::Reset, QDialogButtonBox::ResetRole, "Reset" },
    { QDialogButtonBox::RestoreDefaults, QDialogButtonBox::ResetRole, "Restore Defaults" },
};

/// \brief Priority order used to pick the single primary button when standard buttons are set.
constexpr QDialogButtonBox::StandardButton kPrimaryPriority[] = {
    QDialogButtonBox::Ok,
    QDialogButtonBox::Save,
    QDialogButtonBox::SaveAll,
    QDialogButtonBox::Open,
    QDialogButtonBox::Yes,
    QDialogButtonBox::YesToAll,
    QDialogButtonBox::Retry,
    QDialogButtonBox::Apply,
    QDialogButtonBox::Close,
};

///
/// \brief Selects the single primary standard button from a button mask.
/// \param buttons Standard buttons present in the box.
/// \return Highest-priority primary button, or NoButton when none match.
///
QDialogButtonBox::StandardButton resolvePrimaryButton(QDialogButtonBox::StandardButtons buttons)
{
    for (const QDialogButtonBox::StandardButton candidate : kPrimaryPriority) {
        if (buttons & candidate)
            return candidate;
    }
    return QDialogButtonBox::NoButton;
}

}

///
/// \brief Constructs a horizontal button box.
/// \param parent Parent widget.
///
DialogButtonBox::DialogButtonBox(QWidget *parent)
    : QDialogButtonBox(parent)
{
}

///
/// \brief Constructs a button box with the given orientation.
/// \param orientation Layout orientation.
/// \param parent Parent widget.
///
DialogButtonBox::DialogButtonBox(Qt::Orientation orientation, QWidget *parent)
    : QDialogButtonBox(orientation, parent)
{
}

///
/// \brief Creates the requested standard buttons as ColoredPushButton instances.
/// \param buttons Standard buttons to display.
///
void DialogButtonBox::setStandardButtons(StandardButtons buttons)
{
    QDialogButtonBox::clear();
    _standardButtons.clear();
    _standardTexts.clear();
    _primaryButton = NoButton;

    for (const StandardButtonInfo &info : kStandardButtons) {
        if (!(buttons & info.button))
            continue;

        const QString text = QCoreApplication::translate("QPlatformTheme", info.text);
        auto *button = new ColoredPushButton(this);
        button->setText(text);
        button->setAutoDefault(false);
        button->setDefault(false);
        QDialogButtonBox::addButton(button, info.role);
        _standardButtons.insert(static_cast<int>(info.button), button);
        _standardTexts.insert(static_cast<int>(info.button), text);
    }

    setPrimaryButton(resolvePrimaryButton(buttons));
    updateButtonWidths();
}

///
/// \brief Refreshes button text and sizing after relevant UI changes.
/// \param event Change event being handled.
///
void DialogButtonBox::changeEvent(QEvent *event)
{
    QDialogButtonBox::changeEvent(event);

    if (event->type() == QEvent::LanguageChange) {
        retranslateButtons();
        updateButtonWidths();
    } else if (event->type() == QEvent::FontChange
               || event->type() == QEvent::StyleChange) {
        updateButtonWidths();
    }
}

///
/// \brief Refreshes every present standard button's text for the active language.
///
/// A button the owning dialog has renamed keeps its text: the dialog retranslates it itself.
///
void DialogButtonBox::retranslateButtons()
{
    for (const StandardButtonInfo &info : kStandardButtons) {
        const int key = static_cast<int>(info.button);
        ColoredPushButton *button = _standardButtons.value(key);
        if (!button || button->text() != _standardTexts.value(key))
            continue;
        const QString text = QCoreApplication::translate("QPlatformTheme", info.text);
        button->setText(text);
        _standardTexts.insert(key, text);
    }
}

///
/// \brief Gives Ok, Cancel and Close the widest of those buttons' minimum width.
///
void DialogButtonBox::updateButtonWidths()
{
    constexpr StandardButton kPairedButtons[] = { Ok, Cancel, Close };

    QList<ColoredPushButton *> buttons;
    int width = 0;
    for (const StandardButton which : kPairedButtons) {
        if (ColoredPushButton *button = coloredButton(which)) {
            buttons.append(button);
            width = qMax(width, button->sizeHint().width());
        }
    }
    if (buttons.size() < 2)
        return;

    for (ColoredPushButton *button : buttons)
        button->setMinimumWidth(width);
}

///
/// \brief Returns the button for a standard button role.
/// \param which Standard button to look up.
/// \return Matching button, or nullptr when not present.
///
QPushButton *DialogButtonBox::button(StandardButton which) const
{
    return _standardButtons.value(static_cast<int>(which));
}

///
/// \brief Returns the standard button role backing a button instance.
/// \param button Button created by setStandardButtons().
/// \return Matching standard button, or NoButton when unknown.
///
QDialogButtonBox::StandardButton DialogButtonBox::standardButton(QAbstractButton *button) const
{
    for (auto it = _standardButtons.cbegin(); it != _standardButtons.cend(); ++it) {
        if (it.value() == button)
            return static_cast<StandardButton>(it.key());
    }
    return NoButton;
}

///
/// \brief Paints a standard button with an explicit colour set.
/// \param which Standard button to colour.
/// \param colors Light-theme colour set (the dark variant is derived).
///
void DialogButtonBox::setButtonColors(StandardButton which, const ColoredPushButton::Colors &colors)
{
    if (ColoredPushButton *button = coloredButton(which))
        button->setColors(colors);
}

///
/// \brief Restores a standard button's default palette appearance.
/// \param which Standard button to reset.
///
void DialogButtonBox::clearButtonColors(StandardButton which)
{
    if (ColoredPushButton *button = coloredButton(which))
        button->clearColors();
}

///
/// \brief Marks a standard button as the single primary accent and default button.
/// \param which Standard button to promote, or NoButton to clear primary emphasis.
///
void DialogButtonBox::setPrimaryButton(StandardButton which)
{
    for (ColoredPushButton *button : std::as_const(_standardButtons))
        button->setDefault(false);

    if (_primaryButton != NoButton) {
        if (ColoredPushButton *previous = coloredButton(_primaryButton))
            previous->clearColors();
    }

    _primaryButton = NoButton;
    if (ColoredPushButton *target = coloredButton(which)) {
        _primaryButton = which;
        target->setColors(
            { AppColors::accent(), AppColors::accentHover(), AppColors::accentPressed() });
        target->setDefault(true);
    }
}

///
/// \brief Returns the coloured button backing a standard button role.
/// \param which Standard button to look up.
/// \return Matching button, or nullptr when not present.
///
ColoredPushButton *DialogButtonBox::coloredButton(StandardButton which) const
{
    return _standardButtons.value(static_cast<int>(which));
}

#include "moc_dialogbuttonbox.cpp"
