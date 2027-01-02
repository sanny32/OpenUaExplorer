// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file application.h
/// \brief Declares the application class.
///

#pragma once

#include <QApplication>
#include <QString>

#include "appsettings.h"
#include "apptheme.h"

class QTranslator;

class Application : public QApplication
{
    Q_OBJECT

public:
    ///
    /// \brief Constructs the application, installs the platform style, and applies the initial theme.
    /// \param argc Argument count passed to main.
    /// \param argv Argument vector passed to main.
    ///
    Application(int &argc, char **argv);

    ///
    /// \brief Gives access to the application theme manager.
    /// \return Reference to the application theme manager.
    ///
    AppTheme& theme();

    ///
    /// \brief Returns the running application downcast to this type.
    /// \return Pointer to the global Application instance.
    ///
    static Application *instance();

    ///
    /// \brief Persists the OPC UA timestamp display preference and notifies listeners.
    /// \param mode Timestamp mode to apply.
    ///
    void setTimestampMode(AppSettings::TimestampMode mode);

    ///
    /// \brief Persists Root visibility and notifies open address-space views.
    /// \param visible True to show Root above its children.
    ///
    void setShowRoot(bool visible);

    ///
    /// \brief Persists the value-change highlight preference and notifies listeners.
    /// \param enabled True to highlight value changes in the data-access table.
    ///
    void setHighlightValueChanges(bool enabled);

    ///
    /// \brief Persists the inline array-element preference and notifies listeners.
    /// \param elements Longest array a value cell still spells out element by element.
    ///
    void setInlineArrayElements(int elements);

    ///
    /// \brief Persists the log depth preference and notifies listeners.
    /// \param rows Number of log entries to keep.
    ///
    void setMaxLogRows(int rows);

    ///
    /// \brief Persists the interface language preference and retranslates the running UI.
    /// \param language Language to apply.
    ///
    void setLanguage(AppSettings::Language language);

    ///
    /// \brief Hands the main window the session file the shell started the program with.
    ///
    /// A file named on the command line, and on macOS one dropped on the bundle before the
    /// window exists, is held back until this is called, because nothing is listening for
    /// sessionFileRequested() until the main window has been built.
    ///
    void deliverPendingSessionFile();

    ///
    /// \brief Queues or emits a request to open a saved application session file.
    /// \param path Path to the session file.
    ///
    void requestSessionFile(const QString &path);

signals:
    ///
    /// \brief Emitted when the desktop shell asks the application to open a session file.
    /// \param path Path to the session file.
    ///
    void sessionFileRequested(const QString &path);

    ///
    /// \brief Emitted when the OPC UA timestamp display preference changes.
    /// \param mode The newly applied timestamp mode.
    ///
    void timestampModeChanged(AppSettings::TimestampMode mode);

    ///
    /// \brief Emitted when Root visibility changes in the address space.
    /// \param visible True to show Root above its children.
    ///
    void showRootChanged(bool visible);

    ///
    /// \brief Emitted when the value-change highlight preference changes.
    /// \param enabled The newly applied preference.
    ///
    void highlightValueChangesChanged(bool enabled);

    ///
    /// \brief Emitted when the inline array-element preference changes.
    /// \param elements The newly applied number of array elements a value cell spells out.
    ///
    void inlineArrayElementsChanged(int elements);

    ///
    /// \brief Emitted when the log depth preference changes.
    /// \param rows The newly applied number of log entries to keep.
    ///
    void maxLogRowsChanged(int rows);

    ///
    /// \brief Emitted when the interface language preference changes.
    /// \param language The newly applied language.
    ///
    void languageChanged(AppSettings::Language language);

protected:
    bool event(QEvent *event) override;

private:
    void configureCertificateStore();
    void ensureClientCertificates();
    void applyInitialLanguage();
    void loadTranslatorsFor(AppSettings::Language language);

    AppTheme _theme;
    QTranslator *_appTranslator = nullptr;
    QTranslator *_qtTranslator = nullptr;
    QString _pendingSessionFile;
    bool _sessionFileHandlerReady = false;
};

///
/// \brief Returns the running application downcast to this type.
/// \return Pointer to the global Application instance.
///
inline Application *theApp()
{
    return static_cast<Application *>(qApp);
}
