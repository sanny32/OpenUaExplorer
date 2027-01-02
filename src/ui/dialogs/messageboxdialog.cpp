// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file messageboxdialog.cpp
/// \brief Implements the themed message dialog.
///

#include <QAbstractButton>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>

#include "appcolors.h"
#include "messageboxdialog.h"
#include "widgets/dialogbuttonbar.h"

namespace {

///
/// \brief Widest secondary line rendered before it is elided, in average characters.
///
constexpr int kInformativeTextChars = 90;

}

///
/// \brief Builds an empty message dialog.
/// \param parent Parent widget.
///
MessageBoxDialog::MessageBoxDialog(QWidget *parent)
    : AppBaseDialog(parent)
    , _iconLabel(new QLabel(this))
    , _textLabel(new QLabel(this))
    , _informativeLabel(new QLabel(this))
    , _buttonBox(new DialogButtonBox(this))
{
    setWindowFlag(Qt::WindowStaysOnTopHint, true);

    _iconLabel->setAlignment(Qt::AlignTop);
    _textLabel->setWordWrap(true);
    _textLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    _textLabel->setMinimumWidth(fontMetrics().averageCharWidth() * 60);

    _informativeLabel->setObjectName(QStringLiteral("informativeLabel"));
    _informativeLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QFont informativeFont = _informativeLabel->font();
    if (informativeFont.pointSizeF() > 0)
        informativeFont.setPointSizeF(informativeFont.pointSizeF() * 0.92);
    _informativeLabel->setFont(informativeFont);
    QPalette informativePalette = _informativeLabel->palette();
    informativePalette.setColor(QPalette::WindowText, AppColors::subtitleText());
    _informativeLabel->setPalette(informativePalette);
    _informativeLabel->hide();

    auto *message = new QVBoxLayout;
    message->setSpacing(6);
    message->addWidget(_textLabel);
    message->addWidget(_informativeLabel);

    auto *contentArea = new QWidget(this);
    contentArea->setObjectName(QStringLiteral("contentArea"));
    auto *content = new QHBoxLayout(contentArea);
    content->setContentsMargins(24, 24, 24, 24);
    content->setSpacing(16);
    content->addWidget(_iconLabel, 0, Qt::AlignTop);
    content->addLayout(message, 1);

    auto *buttonBar = new DialogButtonBar(this);
    buttonBar->setObjectName(QStringLiteral("buttonBar"));
    buttonBar->contentLayout()->addWidget(_buttonBox);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(contentArea);
    layout->addWidget(buttonBar);
    setupButtonBar(contentArea, buttonBar);

    connect(_buttonBox, &QDialogButtonBox::clicked,
            this, &MessageBoxDialog::onButtonClicked);

    setIcon(NoIcon);
}

///
/// \brief Sets the message text.
/// \param text Message shown to the user.
///
void MessageBoxDialog::setText(const QString &text)
{
    _textLabel->setText(text);
}

///
/// \brief Sets the secondary text shown in a muted font below the message.
/// \param text Detail such as a file path; long values are elided and kept in the tooltip.
///
/// The line is never wrapped, so a path stays readable instead of breaking mid-segment.
///
void MessageBoxDialog::setInformativeText(const QString &text)
{
    const QFontMetrics metrics = _informativeLabel->fontMetrics();
    _informativeLabel->setText(metrics.elidedText(
        text, Qt::ElideMiddle, metrics.averageCharWidth() * kInformativeTextChars));
    _informativeLabel->setToolTip(text);
    _informativeLabel->setVisible(!text.isEmpty());
}

///
/// \brief Sets the standard icon shown beside the message.
/// \param icon Icon to display.
///
void MessageBoxDialog::setIcon(Icon icon)
{
    QStyle::StandardPixmap pixmap = QStyle::SP_MessageBoxInformation;
    bool hasIcon = true;
    switch (icon) {
    case Information:
        pixmap = QStyle::SP_MessageBoxInformation;
        break;
    case Warning:
        pixmap = QStyle::SP_MessageBoxWarning;
        break;
    case Critical:
        pixmap = QStyle::SP_MessageBoxCritical;
        break;
    case Question:
        pixmap = QStyle::SP_MessageBoxQuestion;
        break;
    case NoIcon:
        hasIcon = false;
        break;
    }

    if (!hasIcon) {
        _iconLabel->clear();
        _iconLabel->hide();
        return;
    }

    int size = style()->pixelMetric(QStyle::PM_MessageBoxIconSize, nullptr, this);
    if (size <= 0)
        size = 32;
    _iconLabel->setPixmap(style()->standardIcon(pixmap, nullptr, this).pixmap(size, size));
    _iconLabel->show();
}

///
/// \brief Creates the requested standard buttons.
/// \param buttons Standard buttons to display.
///
void MessageBoxDialog::setStandardButtons(DialogButtonBox::StandardButtons buttons)
{
    _buttons = buttons;
    _buttonBox->setStandardButtons(buttons);
}

///
/// \brief Makes a standard button the default (activated by Enter).
/// \param button Standard button to focus as the default.
///
void MessageBoxDialog::setDefaultButton(DialogButtonBox::StandardButton button)
{
    _buttonBox->setPrimaryButton(button);
}

///
/// \brief Returns the standard button that closed the dialog.
/// \return Clicked standard button, or NoButton when dismissed without one.
///
DialogButtonBox::StandardButton MessageBoxDialog::clickedButton() const
{
    return _clicked;
}

///
/// \brief Records the clicked standard button and closes the dialog.
/// \param button Button that was clicked.
///
void MessageBoxDialog::onButtonClicked(QAbstractButton *button)
{
    _clicked = _buttonBox->standardButton(button);
    done(_clicked);
}

///
/// \brief Treats Escape or window close as the cancelling button when one exists.
///
void MessageBoxDialog::reject()
{
    if (_clicked == DialogButtonBox::NoButton) {
        for (const DialogButtonBox::StandardButton candidate :
             { DialogButtonBox::Cancel, DialogButtonBox::Close, DialogButtonBox::No,
               DialogButtonBox::Abort }) {
            if (_buttons & candidate) {
                _clicked = candidate;
                break;
            }
        }
    }
    AppBaseDialog::reject();
}

///
/// \brief Shows a themed warning message and returns the chosen button.
///
DialogButtonBox::StandardButton MessageBoxDialog::warning(
    QWidget *parent, const QString &title, const QString &text,
    DialogButtonBox::StandardButtons buttons,
    DialogButtonBox::StandardButton defaultButton)
{
    MessageBoxDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.setIcon(Warning);
    dialog.setText(text);
    dialog.setStandardButtons(buttons);
    if (defaultButton != DialogButtonBox::NoButton)
        dialog.setDefaultButton(defaultButton);
    dialog.exec();
    return dialog.clickedButton();
}

///
/// \brief Shows a themed question message and returns the chosen button.
///
DialogButtonBox::StandardButton MessageBoxDialog::question(
    QWidget *parent, const QString &title, const QString &text,
    DialogButtonBox::StandardButtons buttons,
    DialogButtonBox::StandardButton defaultButton)
{
    MessageBoxDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.setIcon(Question);
    dialog.setText(text);
    dialog.setStandardButtons(buttons);
    if (defaultButton != DialogButtonBox::NoButton)
        dialog.setDefaultButton(defaultButton);
    dialog.exec();
    return dialog.clickedButton();
}

///
/// \brief Shows a themed information message and returns the chosen button.
///
DialogButtonBox::StandardButton MessageBoxDialog::information(
    QWidget *parent, const QString &title, const QString &text,
    DialogButtonBox::StandardButtons buttons,
    DialogButtonBox::StandardButton defaultButton)
{
    MessageBoxDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.setIcon(Information);
    dialog.setText(text);
    dialog.setStandardButtons(buttons);
    if (defaultButton != DialogButtonBox::NoButton)
        dialog.setDefaultButton(defaultButton);
    dialog.exec();
    return dialog.clickedButton();
}

///
/// \brief Shows a themed critical message and returns the chosen button.
///
DialogButtonBox::StandardButton MessageBoxDialog::critical(
    QWidget *parent, const QString &title, const QString &text,
    DialogButtonBox::StandardButtons buttons,
    DialogButtonBox::StandardButton defaultButton)
{
    MessageBoxDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.setIcon(Critical);
    dialog.setText(text);
    dialog.setStandardButtons(buttons);
    if (defaultButton != DialogButtonBox::NoButton)
        dialog.setDefaultButton(defaultButton);
    dialog.exec();
    return dialog.clickedButton();
}

#include "moc_messageboxdialog.cpp"
