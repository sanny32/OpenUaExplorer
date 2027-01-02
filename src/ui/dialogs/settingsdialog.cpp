// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file settingsdialog.cpp
/// \brief Implements the application settings dialog.
///

#include <iterator>

#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QEvent>
#include <QGridLayout>
#include <QListWidget>
#include <QLoggingCategory>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QVector>

#include "appicons.h"
#include "application.h"
#include "appsettings.h"
#include "apptheme.h"
#include "dialogs/settingsdialog.h"
#include "ui_settingsdialog.h"

///
/// \brief Builds the settings dialog and loads the current preferences.
/// \param parent Parent widget.
///
SettingsDialog::SettingsDialog(QWidget *parent)
    : AppBaseDialog(parent)
    , ui(new Ui::SettingsDialog)
{
    ui->setupUi(this);
    setupButtonBar(ui->contentArea, ui->buttonBar);
    ui->themeGroup->setVisible(theApp()->theme().isManualToggleSupported());

    ui->categoryList->setCurrentRow(ui->categoryPages->currentIndex());
    connect(ui->categoryList, &QListWidget::currentRowChanged,
            ui->categoryPages, &QStackedWidget::setCurrentIndex);

    applyCategoryIcons();
    connect(&theApp()->theme(), &AppTheme::colorSchemeChanged,
            this, &SettingsDialog::applyCategoryIcons);

    populateLanguageCombo();
    setupLogCategories();
    loadSettings();
    setDirty(false);

    connect(ui->buttonBox, &QDialogButtonBox::accepted,
            this, &SettingsDialog::acceptChanges);
    connect(ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(ui->buttonBox->button(QDialogButtonBox::Apply), &QPushButton::clicked,
            this, &SettingsDialog::applyChanges);
    connect(ui->resetButton, &QPushButton::clicked,
            this, &SettingsDialog::requestLayoutReset);
    connect(ui->lightThemeButton, &QAbstractButton::clicked,
            this, &SettingsDialog::markDirty);
    connect(ui->darkThemeButton, &QAbstractButton::clicked,
            this, &SettingsDialog::markDirty);
    connect(ui->systemThemeButton, &QAbstractButton::clicked,
            this, &SettingsDialog::markDirty);
    connect(ui->timestampModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SettingsDialog::markDirty);
    connect(ui->languageCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SettingsDialog::markDirty);
    connect(ui->restoreLastSessionCheck, &QAbstractButton::toggled,
            this, &SettingsDialog::markDirty);
    connect(ui->reconnectCheck, &QAbstractButton::toggled,
            this, &SettingsDialog::markDirty);
    connect(ui->reconnectCheck, &QAbstractButton::toggled,
            ui->reconnectIntervalLabel, &QWidget::setEnabled);
    connect(ui->reconnectCheck, &QAbstractButton::toggled,
            ui->reconnectIntervalSpin, &QWidget::setEnabled);
    connect(ui->reconnectIntervalSpin, &QSpinBox::valueChanged,
            this, &SettingsDialog::markDirty);
    connect(ui->showRootCheck, &QAbstractButton::toggled,
            this, &SettingsDialog::markDirty);
    connect(ui->highlightChangesCheck, &QAbstractButton::toggled,
            this, &SettingsDialog::markDirty);
    connect(ui->recursiveFolderDropCheck, &QAbstractButton::toggled,
            this, &SettingsDialog::markDirty);
    connect(ui->folderDropMaxNodesSpin, &QSpinBox::valueChanged,
            this, &SettingsDialog::markDirty);
    connect(ui->inlineArrayElementsSpin, &QSpinBox::valueChanged,
            this, &SettingsDialog::markDirty);
    connect(ui->debugLoggingCheck, &QAbstractButton::toggled,
            this, &SettingsDialog::markDirty);
    connect(ui->maxLogRowsSpin, &QSpinBox::valueChanged,
            this, &SettingsDialog::markDirty);
}

///
/// \brief Destroys the dialog and its generated UI.
///
SettingsDialog::~SettingsDialog()
{
    delete ui;
}

///
/// \brief Reports whether the user asked to restore the default window layout.
/// \return True when the default layout should be re-applied.
///
bool SettingsDialog::layoutResetRequested() const
{
    return _layoutResetRequested;
}

///
/// \brief Creates tabbed checkboxes for application and open62541 logging categories.
///
void SettingsDialog::setupLogCategories()
{
    populateLogCategoryLayout(ui->applicationLogGroupLayout,
                              AppSettings::availableApplicationLogCategories());
    QVector<AppSettings::LogCategory> open62541Categories =
        AppSettings::availableQtOpcUaLogCategories();
    const QVector<AppSettings::LogCategory> sdkCategories =
        AppSettings::availableOpen62541LogCategories();
    for (const AppSettings::LogCategory &category : sdkCategories)
        open62541Categories.append(category);
    populateLogCategoryLayout(ui->open62541LogGroupLayout, open62541Categories);
    for (int column = 0; column < 3; ++column)
        ui->applicationLogGroupLayout->setColumnStretch(column, 1);
    for (int column = 0; column < 3; ++column)
        ui->open62541LogGroupLayout->setColumnStretch(column, 1);
}

///
/// \brief Creates one logging-category checkbox and records it for loading and saving.
/// \param category Logging category to expose.
/// \return Checkbox bound to the category.
///
QCheckBox *SettingsDialog::createLogCategoryCheck(const AppSettings::LogCategory &category)
{
    auto *check = new QCheckBox(category.displayName, ui->logCategoriesGroup);
    check->setObjectName(QStringLiteral("logCategory_%1").arg(category.key));
    check->setToolTip(category.categoryName);
    check->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    connect(check, &QCheckBox::toggled, this, &SettingsDialog::markDirty);
    _logCategoryChecks.insert(category.key, check);
    return check;
}

///
/// \brief Adds logging-category checkboxes to a three-column grid.
/// \param layout Grid that receives the checkboxes.
/// \param categories Ordered category list.
///
void SettingsDialog::populateLogCategoryLayout(
    QGridLayout *layout, const QVector<AppSettings::LogCategory> &categories)
{
    constexpr int rowsPerColumn = 4;
    for (int index = 0; index < categories.size(); ++index) {
        QCheckBox *check = createLogCategoryCheck(categories.at(index));
        layout->addWidget(check, index % rowsPerColumn, index / rowsPerColumn);
    }
}

///
/// \brief Applies theme-matching icons to the category rows.
///
/// The icons come from the light/dark resource sets, so they are re-applied whenever the
/// colour scheme changes.
///
void SettingsDialog::applyCategoryIcons()
{
    static const char *const categoryIcons[] = {"settings", "table", "palette", "logs"};
    const int count = qMin(ui->categoryList->count(), int(std::size(categoryIcons)));
    for (int row = 0; row < count; ++row)
        ui->categoryList->item(row)->setIcon(AppIcons::selectableThemed(QLatin1String(categoryIcons[row])));
}

///
/// \brief Pre-selects the dialog controls from the stored preferences.
///
void SettingsDialog::loadSettings()
{
    AppSettings settings;
    setThemeSelection(settings.themeMode());
    setTimestampSelection(settings.timestampMode());
    setLanguageSelection(settings.language());
    ui->restoreLastSessionCheck->setChecked(settings.restoreLastSessionOnStartup());
    ui->reconnectCheck->setChecked(settings.reconnectEnabled());
    ui->reconnectIntervalSpin->setValue(settings.reconnectIntervalSeconds());
    ui->reconnectIntervalLabel->setEnabled(ui->reconnectCheck->isChecked());
    ui->reconnectIntervalSpin->setEnabled(ui->reconnectCheck->isChecked());
    ui->showRootCheck->setChecked(settings.showRoot());
    ui->highlightChangesCheck->setChecked(settings.highlightValueChanges());
    ui->recursiveFolderDropCheck->setChecked(settings.recursiveFolderDrop());
    ui->folderDropMaxNodesSpin->setRange(AppSettings::minFolderDropMaxNodes,
                                         AppSettings::maxFolderDropMaxNodes);
    ui->folderDropMaxNodesSpin->setValue(settings.folderDropMaxNodes());
    ui->inlineArrayElementsSpin->setRange(AppSettings::minInlineArrayElements,
                                          AppSettings::maxInlineArrayElements);
    ui->inlineArrayElementsSpin->setValue(settings.inlineArrayElements());

    ui->debugLoggingCheck->setChecked(settings.debugLoggingEnabled());
    ui->maxLogRowsSpin->setRange(AppSettings::minMaxLogRows, AppSettings::maxMaxLogRows);
    ui->maxLogRowsSpin->setValue(settings.maxLogRows());

    const QHash<QString, bool> states = settings.logCategoryStates();
    for (auto it = _logCategoryChecks.cbegin(); it != _logCategoryChecks.cend(); ++it)
        it.value()->setChecked(states.value(it.key(), true));
}

///
/// \brief Persists the chosen preferences and applies the theme immediately.
///
void SettingsDialog::applyChanges()
{
    AppSettings settings;

    QHash<QString, bool> states;
    for (auto it = _logCategoryChecks.cbegin(); it != _logCategoryChecks.cend(); ++it)
        states.insert(it.key(), it.value()->isChecked());
    settings.setLogCategoryStates(states);
    settings.setDebugLoggingEnabled(ui->debugLoggingCheck->isChecked());
    QLoggingCategory::setFilterRules(settings.logFilterRules());

    settings.setRestoreLastSessionOnStartup(ui->restoreLastSessionCheck->isChecked());
    settings.setReconnectEnabled(ui->reconnectCheck->isChecked());
    settings.setReconnectIntervalSeconds(ui->reconnectIntervalSpin->value());
    settings.setRecursiveFolderDrop(ui->recursiveFolderDropCheck->isChecked());
    settings.setFolderDropMaxNodes(ui->folderDropMaxNodesSpin->value());

    if (_layoutResetRequested)
        settings.clearLayout();

    if (theApp()->theme().isManualToggleSupported())
        theApp()->theme().setColorSchemePreference(selectedThemeMode());

    theApp()->setTimestampMode(selectedTimestampMode());
    theApp()->setShowRoot(ui->showRootCheck->isChecked());
    theApp()->setHighlightValueChanges(ui->highlightChangesCheck->isChecked());
    theApp()->setInlineArrayElements(ui->inlineArrayElementsSpin->value());
    theApp()->setMaxLogRows(ui->maxLogRowsSpin->value());
    theApp()->setLanguage(selectedLanguage());

    setDirty(false);
}

///
/// \brief Applies pending changes and closes the dialog successfully.
///
void SettingsDialog::acceptChanges()
{
    applyChanges();
    accept();
}

///
/// \brief Marks the main-window layout for restoration when changes are accepted.
///
void SettingsDialog::requestLayoutReset()
{
    _layoutResetRequested = true;
    markDirty();
}

///
/// \brief Updates the checked preview card from the theme index.
/// \param index Theme index.
///
void SettingsDialog::selectThemeCard(int index)
{
    ui->lightThemeButton->setChecked(index == 0);
    ui->darkThemeButton->setChecked(index == 1);
    ui->systemThemeButton->setChecked(index == 2);
}

///
/// \brief Selects the preview card for a stored theme mode.
/// \param mode Stored theme preference.
///
void SettingsDialog::setThemeSelection(AppSettings::ThemeMode mode)
{
    int index = 2;
    if (mode == AppSettings::ThemeMode::Light)
        index = 0;
    else if (mode == AppSettings::ThemeMode::Dark)
        index = 1;
    selectThemeCard(index);
}

///
/// \brief Returns the mode selected by the synchronized theme controls.
/// \return Selected theme preference.
///
AppSettings::ThemeMode SettingsDialog::selectedThemeMode() const
{
    if (ui->lightThemeButton->isChecked())
        return AppSettings::ThemeMode::Light;
    if (ui->darkThemeButton->isChecked())
        return AppSettings::ThemeMode::Dark;
    return AppSettings::ThemeMode::System;
}

///
/// \brief Selects the combo entry for a stored timestamp mode.
/// \param mode Stored timestamp preference.
///
void SettingsDialog::setTimestampSelection(AppSettings::TimestampMode mode)
{
    ui->timestampModeCombo->setCurrentIndex(
        mode == AppSettings::TimestampMode::Utc ? 1 : 0);
}

///
/// \brief Returns the timestamp mode selected in the combo box.
/// \return Selected timestamp preference.
///
AppSettings::TimestampMode SettingsDialog::selectedTimestampMode() const
{
    return ui->timestampModeCombo->currentIndex() == 1
        ? AppSettings::TimestampMode::Utc
        : AppSettings::TimestampMode::LocalTime;
}

///
/// \brief Fills the language combo with the supported languages.
///
/// The "System" entry follows the platform locale and is translatable; the remaining
/// entries carry their own endonyms so they read the same in every language.
///
void SettingsDialog::populateLanguageCombo()
{
    const QSignalBlocker blocker(ui->languageCombo);
    ui->languageCombo->clear();
    ui->languageCombo->addItem(tr("System", "interface language"),
                               static_cast<int>(AppSettings::Language::System));
    ui->languageCombo->addItem(QStringLiteral("English"),
                               static_cast<int>(AppSettings::Language::English));
    ui->languageCombo->addItem(QStringLiteral("Русский"),
                               static_cast<int>(AppSettings::Language::Russian));
    ui->languageCombo->addItem(QStringLiteral("Deutsch"),
                               static_cast<int>(AppSettings::Language::German));
    ui->languageCombo->addItem(QStringLiteral("简体中文"),
                               static_cast<int>(AppSettings::Language::ChineseSimplified));
}

///
/// \brief Selects the combo entry for a stored language preference.
/// \param language Stored language preference.
///
void SettingsDialog::setLanguageSelection(AppSettings::Language language)
{
    const int index = ui->languageCombo->findData(static_cast<int>(language));
    ui->languageCombo->setCurrentIndex(index < 0 ? 0 : index);
}

///
/// \brief Returns the language selected in the combo box.
/// \return Selected language preference.
///
AppSettings::Language SettingsDialog::selectedLanguage() const
{
    const int data = ui->languageCombo->currentData().toInt();
    switch (data) {
    case static_cast<int>(AppSettings::Language::English):
        return AppSettings::Language::English;
    case static_cast<int>(AppSettings::Language::Russian):
        return AppSettings::Language::Russian;
    case static_cast<int>(AppSettings::Language::German):
        return AppSettings::Language::German;
    case static_cast<int>(AppSettings::Language::ChineseSimplified):
        return AppSettings::Language::ChineseSimplified;
    default:
        return AppSettings::Language::System;
    }
}

///
/// \brief Retranslates the generated UI and the code-populated combo entries on a language change.
/// \param event Change event being handled.
///
void SettingsDialog::changeEvent(QEvent *event)
{
    AppBaseDialog::changeEvent(event);

    if (event->type() == QEvent::LanguageChange) {
        const AppSettings::Language language = selectedLanguage();
        ui->retranslateUi(this);
        const QSignalBlocker blocker(ui->languageCombo);
        populateLanguageCombo();
        setLanguageSelection(language);
    }
}

///
/// \brief Enables Apply after a preference or layout action changes.
///
void SettingsDialog::markDirty()
{
    setDirty(true);
}

///
/// \brief Updates whether pending changes can be applied.
/// \param dirty Whether the dialog differs from the last applied state.
///
void SettingsDialog::setDirty(bool dirty)
{
    ui->buttonBox->button(QDialogButtonBox::Apply)->setEnabled(dirty);
}

#include "moc_settingsdialog.cpp"
