// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file appsettings.h
/// \brief Declares the central application settings store.
///

#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QVector>

#include "models/subscriptionitem.h"

///
/// \brief Typed facade over QSettings for application preferences and UI state.
///
/// Groups every persisted preference (color scheme, window geometry, dock and
/// toolbar layout, and per-view element state) behind named accessors so the
/// rest of the code never deals with raw settings keys.
///
class AppSettings
{
public:
    ///
    /// \brief User color-scheme preference.
    ///
    enum class ThemeMode {
        System,
        Light,
        Dark
    };

    ///
    /// \brief Display mode for OPC UA timestamps.
    ///
    enum class TimestampMode {
        LocalTime,
        Utc
    };

    ///
    /// \brief User interface language preference.
    ///
    enum class Language {
        System,
        English,
        Russian,
        German,
        ChineseSimplified
    };

    ///
    /// \brief Default OPC UA session and channel settings for new connections.
    ///
    /// Mirrors the Advanced Settings group of the connection dialog so the last
    /// values a user entered are offered again the next time they open it.
    ///
    struct SessionDefaults {
        /// \brief Session timeout in milliseconds.
        int sessionTimeoutMs = 600000;

        /// \brief Endpoint discovery timeout in milliseconds.
        int endpointTimeoutMs = 10000;

        /// \brief Connection timeout in milliseconds.
        int connectTimeoutMs = 10000;

        /// \brief Read/write request timeout in milliseconds.
        int requestTimeoutMs = 5000;

        /// \brief Secure-channel lifetime in milliseconds.
        int secureChannelLifetimeMs = 600000;

        /// \brief Maximum message size in bytes.
        int maxMessageSizeBytes = 4194304;
    };

    ///
    /// \brief Describes one configurable logging category.
    ///
    struct LogCategory {
        /// \brief Stable settings key and identifier (e.g. "network").
        QString key;

        /// \brief Full Qt logging category name used in filter rules.
        QString categoryName;

        /// \brief Human-readable label shown in the settings dialog.
        QString displayName;
        
        /// \brief Whether the category is enabled when the user has no stored preference.
        bool defaultEnabled = true;
    };

    ///
    /// \brief Returns the catalogue of configurable application logging categories.
    /// \return Ordered list of every application category the user can toggle.
    ///
    static QVector<LogCategory> availableApplicationLogCategories();

    ///
    /// \brief Returns the catalogue of configurable Qt OPC UA plugin logging categories.
    /// \return Ordered list of every Qt OPC UA plugin category the user can toggle.
    ///
    static QVector<LogCategory> availableQtOpcUaLogCategories();

    ///
    /// \brief Returns the catalogue of configurable open62541 SDK logging categories.
    /// \return Ordered list of every open62541 SDK category the user can toggle.
    ///
    static QVector<LogCategory> availableOpen62541LogCategories();

    ///
    /// \brief Returns the catalogue of every configurable logging category.
    /// \return Ordered list of every category the user can toggle.
    ///
    static QVector<LogCategory> availableLogCategories();

    ///
    /// \brief Returns the enabled state of every configurable logging category.
    /// \return Map from category key to enabled state, falling back to per-category defaults.
    ///
    QHash<QString, bool> logCategoryStates() const;

    ///
    /// \brief Stores the enabled state of the configurable logging categories.
    /// \param states Map from category key to enabled state.
    ///
    void setLogCategoryStates(const QHash<QString, bool> &states);

    ///
    /// \brief Reports whether debug messages reach the log.
    /// \return True when the enabled categories also log at debug level.
    ///
    bool debugLoggingEnabled() const;

    ///
    /// \brief Stores whether debug messages reach the log.
    /// \param enabled True to let the enabled categories log at debug level.
    ///
    void setDebugLoggingEnabled(bool enabled);

    /// \brief Number of log entries kept when the user has expressed no preference.
    static constexpr int defaultMaxLogRows = 5000;

    /// \brief Smallest log depth the application accepts.
    static constexpr int minMaxLogRows = 100;

    /// \brief Largest log depth the application accepts.
    static constexpr int maxMaxLogRows = 1000000;

    ///
    /// \brief Returns how many log entries the application keeps.
    /// \return Stored row cap, clamped to the supported range.
    ///
    int maxLogRows() const;

    ///
    /// \brief Stores how many log entries the application keeps.
    /// \param rows Row cap, clamped to the supported range.
    ///
    void setMaxLogRows(int rows);

    ///
    /// \brief Builds the QLoggingCategory filter rules from the stored preferences.
    /// \return Newline-separated rule string suitable for QLoggingCategory::setFilterRules().
    ///
    QString logFilterRules() const;

    ///
    /// \brief Returns the stored default session settings for new connections.
    /// \return Saved session defaults, or built-in defaults when none are stored.
    ///
    SessionDefaults sessionDefaults() const;

    ///
    /// \brief Stores the default session settings for new connections.
    /// \param defaults Session defaults to persist.
    ///
    void setSessionDefaults(const SessionDefaults &defaults);

    ///
    /// \brief Returns the stored color-scheme preference.
    /// \return Saved theme mode, or ThemeMode::System when none is stored.
    ///
    ThemeMode themeMode() const;

    ///
    /// \brief Stores the color-scheme preference.
    /// \param mode Theme mode to persist.
    ///
    void setThemeMode(ThemeMode mode);

    ///
    /// \brief Keeps the first toolbar choice across launches and display changes.
    /// \param suggested Platform and screen default when no preference exists.
    ///
    bool initializeCompactToolbar(bool suggested);

    ///
    /// \brief Stores the preferred main toolbar mode.
    /// \param compact True for labels beside smaller icons.
    ///
    void setCompactToolbar(bool compact);

    ///
    /// \brief Returns the stored OPC UA timestamp display preference.
    /// \return Saved timestamp mode, or TimestampMode::Utc when none is stored.
    ///
    TimestampMode timestampMode() const;

    ///
    /// \brief Stores the OPC UA timestamp display preference.
    /// \param mode Timestamp mode to persist.
    ///
    void setTimestampMode(TimestampMode mode);

    ///
    /// \brief Returns the stored user interface language preference.
    /// \return Saved language, or Language::System when none is stored.
    ///
    Language language() const;

    ///
    /// \brief Stores the user interface language preference.
    /// \param language Language to persist.
    ///
    void setLanguage(Language language);

    ///
    /// \brief Returns the saved top-level window geometry.
    /// \return Window geometry blob, or an empty array when none is stored.
    ///
    QByteArray windowGeometry() const;

    ///
    /// \brief Stores the top-level window geometry.
    /// \param geometry Geometry blob from QWidget::saveGeometry().
    ///
    void setWindowGeometry(const QByteArray &geometry);

    ///
    /// \brief Returns the saved dock and toolbar layout state.
    /// \return Window state blob, or an empty array when none is stored.
    ///
    QByteArray windowState() const;

    ///
    /// \brief Stores the dock and toolbar layout state.
    /// \param state State blob from QMainWindow::saveState().
    ///
    void setWindowState(const QByteArray &state);

    ///
    /// \brief Returns the saved central splitter state.
    /// \return Splitter state blob, or an empty array when none is stored.
    ///
    QByteArray centralSplitterState() const;

    ///
    /// \brief Stores the central splitter state.
    /// \param state State blob from QSplitter::saveState().
    ///
    void setCentralSplitterState(const QByteArray &state);

    ///
    /// \brief Returns the saved data-access tab page index.
    /// \return Stored page index, or 0 when none is stored.
    ///
    int dataAccessPage() const;

    ///
    /// \brief Stores the data-access tab page index.
    /// \param page Page index to persist.
    ///
    void setDataAccessPage(int page);

    ///
    /// \brief Returns the data-access pages the user closed.
    /// \return Stored page values, or an empty list when none is stored.
    ///
    QList<int> closedDataAccessPages() const;

    ///
    /// \brief Stores the data-access pages the user closed.
    /// \param pages Page values to persist.
    ///
    void setClosedDataAccessPages(const QList<int> &pages);

    ///
    /// \brief Reports whether the trend panel should be shown.
    /// \return True when the panel is visible, defaulting to true.
    ///
    bool trendPanelVisible() const;

    ///
    /// \brief Stores whether the trend panel is shown.
    /// \param visible True when the panel is visible.
    ///
    void setTrendPanelVisible(bool visible);

    ///
    /// \brief Reports whether the saved window layout should be restored at startup.
    /// \return True when the layout should be restored, defaulting to true.
    ///
    bool restoreLayoutOnStartup() const;

    ///
    /// \brief Stores whether the saved window layout should be restored at startup.
    /// \param enabled True to restore the layout on the next launch.
    ///
    void setRestoreLayoutOnStartup(bool enabled);

    ///
    /// \brief Reports whether the workspace left behind by the last run should be restored.
    /// \return True when the last session should be restored, defaulting to false.
    ///
    bool restoreLastSessionOnStartup() const;

    ///
    /// \brief Stores whether the workspace left behind by the last run should be restored.
    /// \param enabled True to stage the last named session or autosaved workspace.
    ///
    void setRestoreLastSessionOnStartup(bool enabled);

    ///
    /// \brief Reports whether a lost connection should be retried automatically.
    /// \return True when reconnect attempts are enabled, defaulting to true.
    ///
    bool reconnectEnabled() const;

    ///
    /// \brief Stores whether a lost connection should be retried automatically.
    /// \param enabled True to retry until the server answers again.
    ///
    void setReconnectEnabled(bool enabled);

    ///
    /// \brief Reports whether Root is visible in the address space.
    /// \return False by default.
    ///
    bool showRoot() const;

    ///
    /// \brief Stores the address-space Root visibility preference.
    /// \param visible True to show Root above its children.
    ///
    void setShowRoot(bool visible);

    ///
    /// \brief Reports whether the data-access table washes cells whose value changed.
    /// \return True when change highlighting is enabled, defaulting to false.
    ///
    bool highlightValueChanges() const;

    ///
    /// \brief Stores whether the data-access table washes cells whose value changed.
    /// \param enabled True to highlight value changes.
    ///
    void setHighlightValueChanges(bool enabled);

    ///
    /// \brief Reports whether a node dropped on Data Access contributes its whole subtree.
    /// \return True when the subtree is crawled, defaulting to false.
    ///
    bool recursiveFolderDrop() const;

    ///
    /// \brief Stores whether a node dropped on Data Access contributes its whole subtree.
    /// \param enabled True to crawl the subtree, false to list the direct variables only.
    ///
    void setRecursiveFolderDrop(bool enabled);

    /// \brief Variables one dropped node contributes when the user has expressed no preference.
    static constexpr int defaultFolderDropMaxNodes = 100;

    /// \brief Smallest number of variables one dropped node may contribute.
    static constexpr int minFolderDropMaxNodes = 1;

    /// \brief Largest number of variables one dropped node may contribute.
    static constexpr int maxFolderDropMaxNodes = 1000;

    ///
    /// \brief Returns how many variables one dropped node may add to Data Access.
    /// \return Stored cap, clamped to the supported range.
    ///
    int folderDropMaxNodes() const;

    ///
    /// \brief Stores how many variables one dropped node may add to Data Access.
    /// \param nodes Cap, clamped to the supported range.
    ///
    void setFolderDropMaxNodes(int nodes);

    /// \brief Smallest number of array elements a value cell may spell out.
    static constexpr int minInlineArrayElements = 0;

    /// \brief Largest number of array elements a value cell may spell out.
    static constexpr int maxInlineArrayElements = 50;

    ///
    /// \brief Returns how many array elements a value cell spells out before naming the array.
    /// \return Stored element count, clamped to the supported range.
    ///
    int inlineArrayElements() const;

    ///
    /// \brief Stores how many array elements a value cell spells out before naming the array.
    /// \param elements Element count, clamped to the supported range.
    ///
    void setInlineArrayElements(int elements);

    ///
    /// \brief Returns the delay between two reconnect attempts.
    /// \return Interval in seconds, clamped to the supported range.
    ///
    int reconnectIntervalSeconds() const;

    ///
    /// \brief Stores the delay between two reconnect attempts.
    /// \param seconds Interval in seconds, clamped to the supported range.
    ///
    void setReconnectIntervalSeconds(int seconds);

    ///
    /// \brief Returns the named session file selected for restoration at startup.
    /// \return Stored session path, or an empty string when autosave should be used.
    ///
    QString lastSavedSessionPath() const;

    ///
    /// \brief Stores the named session file that takes priority over autosave at startup.
    /// \param path Session file path, or an empty string to restore from autosave.
    ///
    void setLastSavedSessionPath(const QString &path);

    ///
    /// \brief Returns the user-created subscriptions persisted from the last session.
    /// \return Custom subscriptions in stored order, or an empty vector when none are stored.
    ///
    QVector<SubscriptionItem> customSubscriptions() const;

    ///
    /// \brief Stores the user-created subscriptions to restore on the next launch.
    /// \param subscriptions Custom subscriptions to persist; built-in ones are ignored.
    ///
    void setCustomSubscriptions(const QVector<SubscriptionItem> &subscriptions);

    ///
    /// \brief Returns the stored edits applied to the built-in subscriptions.
    /// \return Overrides keyed by built-in subscription id, or an empty vector when none exist.
    ///
    QVector<SubscriptionItem> builtinSubscriptionOverrides() const;

    /// \brief Layout the stored built-in subscription overrides were written with.
    static constexpr int builtinSubscriptionSchema = 2;

    ///
    /// \brief Returns the schema the stored built-in subscription overrides were written with.
    /// \return Stored schema version; 1 for settings written before renames were marked.
    ///
    int storedBuiltinSubscriptionSchema() const;

    ///
    /// \brief Stores the edits applied to the built-in subscriptions.
    /// \param subscriptions Overrides to persist; leave the name empty to keep the factory name.
    ///
    void setBuiltinSubscriptionOverrides(const QVector<SubscriptionItem> &subscriptions);

    ///
    /// \brief Returns the saved element state for a named view.
    /// \param viewKey Stable identifier of the view (its object name).
    /// \return State blob, or an empty array when none is stored.
    ///
    QByteArray viewState(const QString &viewKey) const;

    ///
    /// \brief Stores the element state for a named view.
    /// \param viewKey Stable identifier of the view (its object name).
    /// \param state State blob produced by the view.
    ///
    void setViewState(const QString &viewKey, const QByteArray &state);

    ///
    /// \brief Removes the saved window geometry, layout, and per-view element state.
    ///
    /// Leaves user preferences (theme, restore-on-startup) untouched.
    ///
    void clearLayout();
};
