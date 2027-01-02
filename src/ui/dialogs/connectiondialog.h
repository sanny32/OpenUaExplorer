// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file connectiondialog.h
/// \brief Declares the OPC UA connection dialog.
///

#pragma once

#include <QList>
#include <QMap>
#include "opcua/pkimanager.h"

#include "dialogs/appbasedialog.h"
#include "opcua/endpointhistorystore.h"
#include "opcua/connectionprofile.h"
#include "opcua/opcuatypes.h"
#include "opcua/secretstore.h"

namespace Ui {
class ConnectionDialog;
}

///
/// \brief Dialog for configuring and opening an OPC UA connection.
///
class ConnectionDialog : public AppBaseDialog
{
    Q_OBJECT

public:
    ///
    /// \brief Builds the dialog and initialises its history, certificate panels, and controls.
    /// \param parent Parent widget.
    ///
    explicit ConnectionDialog(QWidget *parent = nullptr);

    ///
    /// \brief Saves the last endpoint URL and destroys the dialog.
    ///
    ~ConnectionDialog() override;

    ///
    /// \brief Sets the backend used for discovery and subscribes to its results.
    /// \param backend OPC UA backend.
    ///
    void setBackend(class OpcUaBackend *backend);

    ///
    /// \brief Pre-fills the dialog from a saved profile so a favourite opens ready to connect.
    /// \param profile Profile whose endpoint, authentication, and timeouts are applied.
    ///
    void setProfile(const ConnectionProfile &profile);

    ///
    /// \brief Builds a connection profile from the dialog's current selections.
    /// \return Connection settings selected by the user.
    ///
    ConnectionProfile profile() const;

    ///
    /// \brief Returns the entered username password.
    /// \return Username password.
    ///
    QString password() const;

    ///
    /// \brief Returns the password for the imported private key.
    /// \return Imported private key password.
    ///
    QString privateKeyPassword() const;

    ///
    /// \brief Reports whether the entered password should be kept in the credential store.
    /// \return True when the user asked to be remembered.
    ///
    bool rememberCredentials() const;

private slots:
    void discoverEndpoints();
    void findServers();
    void handleEndpoints(QList<EndpointInfo> endpoints, const QString &error);
    void updateEndpointSelection();
    void updateAuthenticationFields();
    void browseCertificateAuthCertificate();
    void browseCertificateAuthPrivateKey();
    void chooseClientCertificate();
    void generateClientCertificate();
    void handleClientCertificateAction();
    void viewClientCertificateDetails();
    void viewServerCertificateDetails();
    void toggleServerCertificateTrust();
    void manageTrustList();
    void validateAndAccept();

private:
    void setupEndpointHistory();
    void restoreConnectionFor(const QString &endpointUrl);
    void applyStoredPassword(const QString &profileId, SecretStore::Secret secret,
                             const QString &value, const QString &error);
    void setupCertificatePanels();
    void setupAnonymousNotice();
    void setupControls();
    void setupConnections();
    void applySessionDefaults();
    void saveSessionDefaults();
    int currentAuthentication() const;
    void setupServerTrustSection();
    QByteArray selectedServerCertificate() const;
    bool isTrusted(const QByteArray &certificate) const;
    void updateServerTrustState();
    void saveLastEndpointUrl();
    void forgetEndpointUrl(const QString &endpointUrl);
    void resetDiscovery(bool keepSelection = false);
    void beginEndpointDiscovery();
    void endEndpointDiscovery();
    void refreshClientIdentities();
    void changeClientIdentity();
    void selectClientIdentity(PkiManager::KeyType type, bool localOnly = false);
    void restoreClientIdentity(const ConnectionProfile &profile);
    void selectLocalClientCertificate();
    void selectImportedClientCertificate(const QString &certificate, const QString &key);
    void updateClientCertificate();
    void updateClientCertificateAction();
    void showCertificateDetails(const QByteArray &certificate,
                                const QString &certificatePath = QString());

    Ui::ConnectionDialog *ui;
    class OpcUaBackend *_service = nullptr;
    SecretStore *_secretStore;
    EndpointHistoryStore _endpointHistoryStore;
    QString _presetId;
    QString _restoredEndpointUrl;
    QString _restoredSecretScope;
    bool _connectAfterDiscovery = false;
    QString _lastEnteredEndpointUrl;
    QString _pendingSecurityPolicy;
    int _pendingSecurityMode = -1;
    PkiManager::KeyType _keyType = PkiManager::KeyType::Rsa;
    QMap<PkiManager::KeyType, QPair<QString, QString>> _importedIdentities;
    QString _clientCertificateFile;
    QString _privateKeyFile;
    int _selectedSecurityModeValue = 1;
    bool _secureChannel = false;
    bool _discoveringEndpoints = false;
};
