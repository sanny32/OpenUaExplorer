// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file connectiondialog.cpp
/// \brief Implements the OPC UA connection dialog.
///

#include <algorithm>

#include <QAction>
#include <QComboBox>
#include <QCursor>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSslCertificate>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QStringList>
#include <QStyle>
#include <QUuid>

#include "appcolors.h"
#include "appicons.h"
#include "appsettings.h"
#include "certificatedetailsdialog.h"
#include "certificatesdialog.h"
#include "connectiondialog.h"
#include "findserversdialog.h"
#include "messageboxdialog.h"
#include "opcua/certificateinfo.h"
#include "opcua/opcuabackend.h"
#include "opcua/recentconnectionstore.h"
#include "opcua/connectionprofilevalidator.h"
#include "opcua/pkimanager.h"
#include "ui_connectiondialog.h"
#include "widgets/certificatesummarywidget.h"
#include "widgets/coloredpushbutton.h"
#include "widgets/endpointdiscoverywidget.h"
#include "widgets/historycombobox.h"

///
/// \brief Builds the dialog and initialises its history, certificate panels, and controls.
/// \param parent Parent widget.
///
ConnectionDialog::ConnectionDialog(QWidget *parent)
    : AppBaseDialog(parent)
    , ui(new Ui::ConnectionDialog)
    , _secretStore(new SecretStore(this))
{
    ui->setupUi(this);
    setupButtonBar(ui->contentArea, ui->buttonBar);

    connect(_secretStore, &SecretStore::readFinished,
            this, &ConnectionDialog::applyStoredPassword);

    setupEndpointHistory();
    setupCertificatePanels();
    setupAnonymousNotice();
    setupControls();
    setupConnections();
    applySessionDefaults();
    updateAuthenticationFields();
    restoreConnectionFor(_lastEnteredEndpointUrl);
}

///
/// \brief Seeds the Advanced Settings controls from the application-wide session defaults.
///
void ConnectionDialog::applySessionDefaults()
{
    const AppSettings::SessionDefaults defaults = AppSettings().sessionDefaults();
    ui->sessionTimeoutSpinBox->setValue(defaults.sessionTimeoutMs);
    ui->endpointTimeoutSpinBox->setValue(defaults.endpointTimeoutMs);
    ui->connectTimeoutSpinBox->setValue(defaults.connectTimeoutMs);
    ui->requestTimeoutSpinBox->setValue(defaults.requestTimeoutMs);
    ui->secureChannelLifetimeSpinBox->setValue(defaults.secureChannelLifetimeMs);
    ui->maxMessageSizeSpinBox->setValue(defaults.maxMessageSizeBytes);
}

///
/// \brief Persists the Advanced Settings controls as the application-wide session defaults.
///
void ConnectionDialog::saveSessionDefaults()
{
    AppSettings::SessionDefaults defaults;
    defaults.sessionTimeoutMs = ui->sessionTimeoutSpinBox->value();
    defaults.endpointTimeoutMs = ui->endpointTimeoutSpinBox->value();
    defaults.connectTimeoutMs = ui->connectTimeoutSpinBox->value();
    defaults.requestTimeoutMs = ui->requestTimeoutSpinBox->value();
    defaults.secureChannelLifetimeMs = ui->secureChannelLifetimeSpinBox->value();
    defaults.maxMessageSizeBytes = ui->maxMessageSizeSpinBox->value();
    AppSettings().setSessionDefaults(defaults);
}

///
/// \brief Populates the endpoint URL combo box from the persisted history.
///
void ConnectionDialog::setupEndpointHistory()
{
    QStringList defaultEndpoints;
    for (int index = 0; index < ui->discoveryUrlComboBox->count(); ++index)
        defaultEndpoints.append(ui->discoveryUrlComboBox->itemText(index));

    _endpointHistoryStore.seedIfUninitialized(defaultEndpoints);
    const QStringList endpointHistory = _endpointHistoryStore.history();

    ui->discoveryUrlComboBox->setActionEntry(tr("Find Servers..."));
    ui->discoveryUrlComboBox->setHistory(endpointHistory);
    _lastEnteredEndpointUrl = endpointHistory.isEmpty() ? QString() : endpointHistory.constFirst();
    ui->discoveryUrlComboBox->setEditText(_lastEnteredEndpointUrl);
}

///
/// \brief Restores how this server was connected the last time it was used.
///
/// The recent-connection history keeps the authentication method, the user name and the
/// endpoint that was picked, and the password lives in the credential store when the user
/// asked to remember it. Reopening the dialog for a known server therefore starts where the
/// last connection left off instead of at the defaults.
///
/// \param endpointUrl Endpoint URL the dialog currently shows.
///
void ConnectionDialog::restoreConnectionFor(const QString &endpointUrl)
{
    // Reaching the same server again is not a change of server: whatever the user has typed
    // by now stays, and only a different URL starts the panel over.
    const QString wanted = endpointUrl.trimmed();
    if (wanted == _restoredEndpointUrl)
        return;

    _restoredEndpointUrl = wanted;
    _restoredSecretScope.clear();
    ui->rememberCheckBox->setChecked(false);
    ui->passwordEdit->clear();
    if (wanted.isEmpty())
        return;

    const QList<ConnectionProfile> recent = RecentConnectionStore().connections();
    const auto match = std::find_if(
        recent.cbegin(), recent.cend(), [&wanted](const ConnectionProfile &profile) {
            return profile.endpointUrl == wanted;
        });
    if (match == recent.cend())
        return;

    // Connecting the same server again continues its profile instead of starting a new one,
    // so the stored password keeps being found and sessions keep a stable identity.
    _presetId = match->id;
    _restoredSecretScope = match->secretScope();

    const int authValue = static_cast<int>(match->authentication);
    const int authIndex = ui->authenticationComboBox->findData(authValue);
    ui->authenticationComboBox->setCurrentIndex(
        authIndex >= 0 ? authIndex
                       : qBound(0, authValue, ui->authenticationComboBox->count() - 1));
    ui->usernameEdit->setText(match->username);

    restoreClientIdentity(*match);

    // Discovery re-selects the endpoint that was connected last time.
    _pendingSecurityPolicy = match->securityPolicy;
    _pendingSecurityMode = match->securityMode;

    updateAuthenticationFields();
    if (!_restoredSecretScope.isEmpty())
        _secretStore->read(_restoredSecretScope, SecretStore::Secret::Password);
}

///
/// \brief Fills in the password the credential store held for the restored server.
///
/// The read is asynchronous, so anything the user typed in the meantime wins, and a result
/// for a server that is no longer shown is dropped.
///
/// \param profileId Name the secret was filed under.
/// \param secret Which secret was read.
/// \param value Stored password, null when nothing was kept.
/// \param error Read error, if any.
///
void ConnectionDialog::applyStoredPassword(const QString &profileId, SecretStore::Secret secret,
                                           const QString &value, const QString &error)
{
    if (secret != SecretStore::Secret::Password || profileId != _restoredSecretScope)
        return;
    if (!error.isEmpty() || value.isNull() || !ui->passwordEdit->text().isEmpty())
        return;

    ui->passwordEdit->setText(value);
    ui->rememberCheckBox->setChecked(true);
}

///
/// \brief Configures the server and client certificate panels, seeding any existing
///        auto-generated client certificate.
///
void ConnectionDialog::setupCertificatePanels()
{
    ui->serverCertificateWidget->setTitle(tr("Server Certificate"));
    ui->serverCertificateWidget->setHint(
        tr("Select an endpoint that provides a server certificate."));
    ui->serverCertificateWidget->clear();

    ui->clientCertificateWidget->setTitle(tr("Client Certificate"));
    ui->clientCertificateWidget->setEmptyText(tr("No client certificate"));

    refreshClientIdentities();
    ui->clientCertificateComboBox->setSizePolicy(
        QSizePolicy::Expanding, ui->clientCertificateComboBox->sizePolicy().verticalPolicy());
    ui->clientCertificateLayout->setStretch(1, 1);
    ui->clientCertificateLayout->setStretch(2, 0);
    setupServerTrustSection();

    selectClientIdentity(PkiManager::KeyType::Rsa);
}

///
/// \brief Styles the notice that stands in for the credential fields under Anonymous.
///
void ConnectionDialog::setupAnonymousNotice()
{
    ui->anonymousNoticeIcon->setIcon(QStringLiteral("info"), QSize(16, 16));
    // qlementine leaves a plain QFrame's stylesheet background unpainted without this.
    ui->anonymousNotice->setAttribute(Qt::WA_StyledBackground, true);
    ui->anonymousNotice->setStyleSheet(QStringLiteral(
        "#anonymousNotice { background-color: %1; border: 1px solid %2; border-radius: 8px; }")
        .arg(AppColors::noticeNeutralBackground().name(),
             AppColors::noticeNeutralBorder().name()));
    ui->anonymousNoticeTitle->setStyleSheet(
        QStringLiteral("color: %1; font-weight: 600; background: transparent;")
            .arg(AppColors::titleText().name()));
    ui->anonymousNoticeText->setStyleSheet(
        QStringLiteral("color: %1; background: transparent;")
            .arg(AppColors::subtitleText().name()));
}

///
/// \brief Applies icons, colours, and the password visibility toggle.
///
void ConnectionDialog::setupControls()
{
    ui->statusIconLabel->setIcon(QStringLiteral("disconnected"), QSize(16, 16));
    ui->connectButton->setColors(
        { AppColors::accent(), AppColors::accentHover(), AppColors::accentPressed() });
    ui->getEndpointsButton->setIcon(QStringLiteral("search"));

    ui->certificateLayout->setAlignment(ui->certificateBrowseButton, Qt::AlignLeft);
    ui->certificateLayout->setAlignment(ui->privateKeyBrowseButton, Qt::AlignLeft);
    ui->certificateBrowseButton->setFixedHeight(ui->certificateEdit->sizeHint().height());
    ui->privateKeyBrowseButton->setFixedHeight(ui->privateKeyEdit->sizeHint().height());

    for (QLineEdit *edit : { ui->passwordEdit, ui->privateKeyPasswordEdit }) {
        QAction *toggle = edit->addAction(
            AppIcons::themed(QStringLiteral("eye")), QLineEdit::TrailingPosition);
        toggle->setCheckable(true);
        auto refreshToggle = [edit, toggle, this] {
            const bool shown = toggle->isChecked();
            edit->setEchoMode(shown ? QLineEdit::Normal : QLineEdit::Password);
            toggle->setIcon(AppIcons::themed(
                shown ? QStringLiteral("eye-off") : QStringLiteral("eye")));
            toggle->setToolTip(shown ? tr("Hide password") : tr("Show password"));
        };
        refreshToggle();
        connect(toggle, &QAction::toggled, this, refreshToggle);
    }
}

///
/// \brief Wires the dialog widgets to their handlers.
///
void ConnectionDialog::setupConnections()
{
    connect(ui->cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(ui->connectButton, &QPushButton::clicked,
            this, &ConnectionDialog::validateAndAccept);
    connect(ui->getEndpointsButton, &QPushButton::clicked,
            this, &ConnectionDialog::discoverEndpoints);
    connect(ui->endpointsWidget, &EndpointDiscoveryWidget::currentEndpointChanged,
            this, &ConnectionDialog::updateEndpointSelection);
    connect(ui->discoveryUrlComboBox, QOverload<int>::of(&QComboBox::activated),
            this, [this](int index) {
        resetDiscovery();
        _lastEnteredEndpointUrl = ui->discoveryUrlComboBox->itemText(index);
        restoreConnectionFor(_lastEnteredEndpointUrl);
    });
    connect(ui->discoveryUrlComboBox, &HistoryComboBox::itemRemoved,
            this, &ConnectionDialog::forgetEndpointUrl);
    // Let the combo box finish handling its popup event before entering a modal loop.
    connect(ui->discoveryUrlComboBox, &HistoryComboBox::actionTriggered,
            this, &ConnectionDialog::findServers, Qt::QueuedConnection);
    connect(ui->discoveryUrlComboBox->lineEdit(), &QLineEdit::textEdited,
            this, [this](const QString &text) {
        resetDiscovery();
        _lastEnteredEndpointUrl = text;
    });
    connect(ui->discoveryUrlComboBox->lineEdit(), &QLineEdit::editingFinished, this, [this]() {
        saveLastEndpointUrl();
        ui->discoveryUrlComboBox->lineEdit()->setCursorPosition(0);
        restoreConnectionFor(_lastEnteredEndpointUrl);
    });
    connect(ui->authenticationComboBox,
            QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ConnectionDialog::updateAuthenticationFields);
    connect(ui->certificateBrowseButton, &QPushButton::clicked,
            this, &ConnectionDialog::browseCertificateAuthCertificate);
    connect(ui->privateKeyBrowseButton, &QPushButton::clicked,
            this, &ConnectionDialog::browseCertificateAuthPrivateKey);
    connect(ui->certificateEdit, &QLineEdit::textChanged, this, [this](const QString &text) {
        _clientCertificateFile = text;
        updateClientCertificate();
    });
    connect(ui->privateKeyEdit, &QLineEdit::textChanged, this, [this](const QString &text) {
        _privateKeyFile = text;
    });
    connect(ui->clientCertificateComboBox,
            QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ConnectionDialog::changeClientIdentity);
    connect(ui->clientCertificateViewButton, &QPushButton::clicked,
            this, &ConnectionDialog::handleClientCertificateAction);
    connect(ui->clientCertificateWidget, &CertificateSummaryWidget::viewDetailsRequested,
            this, &ConnectionDialog::viewClientCertificateDetails);
    connect(ui->serverCertificateWidget, &CertificateSummaryWidget::viewDetailsRequested,
            this, &ConnectionDialog::viewServerCertificateDetails);
    connect(ui->serverTrustButton, &QPushButton::clicked,
            this, &ConnectionDialog::toggleServerCertificateTrust);
    connect(ui->trustListManageButton, &QPushButton::clicked,
            this, &ConnectionDialog::manageTrustList);
}

///
/// \brief Returns the selected authentication mode.
/// \return Selected authentication mode value.
///
int ConnectionDialog::currentAuthentication() const
{
    return ui->authenticationComboBox->currentData().isValid()
        ? ui->authenticationComboBox->currentData().toInt()
        : ui->authenticationComboBox->currentIndex();
}

///
/// \brief Saves the last endpoint URL and destroys the dialog.
///
ConnectionDialog::~ConnectionDialog()
{
    endEndpointDiscovery();
    saveLastEndpointUrl();
    delete ui;
}

///
/// \brief Sets the backend used for discovery and subscribes to its results.
/// \param backend OPC UA backend.
///
void ConnectionDialog::setBackend(OpcUaBackend *backend)
{
    if (_service) {
        endEndpointDiscovery();
        disconnect(_service, nullptr, this, nullptr);
    }
    _service = backend;
    if (_service) {
        connect(_service, &OpcUaBackend::endpointsDiscovered,
                this, &ConnectionDialog::handleEndpoints);
    }
}

///
/// \brief Builds a connection profile from the dialog's current selections.
/// \return Connection settings selected by the user.
///
ConnectionProfile ConnectionDialog::profile() const
{
    ConnectionProfile result;
    result.id = _presetId.isEmpty()
        ? QUuid::createUuid().toString(QUuid::WithoutBraces)
        : _presetId;
    if (ui->endpointsWidget->hasSelection()) {
        const EndpointInfo endpoint = ui->endpointsWidget->currentEndpoint();
        result.name = endpoint.endpointUrl;
        result.endpointUrl = endpoint.endpointUrl;
        result.securityPolicy = endpoint.securityPolicy;
        result.securityMode = endpoint.securityModeValue;
    } else {
        result.name = ui->discoveryUrlComboBox->currentText();
        result.endpointUrl = result.name;
        result.securityPolicy = QStringLiteral("None");
        result.securityMode = 1;
    }
    result.authentication =
        static_cast<ConnectionProfile::Authentication>(currentAuthentication());
    result.username = ui->usernameEdit->text();
    result.clientCertificateFile = _clientCertificateFile;
    result.privateKeyFile = _privateKeyFile;
    result.sessionTimeoutMs = ui->sessionTimeoutSpinBox->value();
    result.connectTimeoutMs = ui->connectTimeoutSpinBox->value();
    result.secureChannelLifetimeMs = ui->secureChannelLifetimeSpinBox->value();
    result.endpointTimeoutMs = ui->endpointTimeoutSpinBox->value();
    result.requestTimeoutMs = ui->requestTimeoutSpinBox->value();
    result.maxMessageSizeBytes = ui->maxMessageSizeSpinBox->value();
    return result;
}

///
/// \brief Pre-fills the dialog from a saved profile so a favourite opens ready to connect.
/// \param profile Profile whose id, endpoint, authentication, and timeouts are applied.
///
void ConnectionDialog::setProfile(const ConnectionProfile &profile)
{
    if (profile.endpointUrl.isEmpty())
        return;

    // The caller knows better than the history what this dialog is for, so a restore that is
    // still on its way must not write over it.
    _presetId = profile.id;
    _restoredEndpointUrl = profile.endpointUrl;
    _restoredSecretScope.clear();
    resetDiscovery();
    _lastEnteredEndpointUrl = profile.endpointUrl;
    {
        const QSignalBlocker blocker(ui->discoveryUrlComboBox);
        ui->discoveryUrlComboBox->setEditText(profile.endpointUrl);
        ui->discoveryUrlComboBox->lineEdit()->setCursorPosition(0);
    }

    // Until an endpoint is discovered the combo box holds the designer items, which carry no
    // user data; there the authentication mode is the item position.
    const int authValue = static_cast<int>(profile.authentication);
    const int authIndex = ui->authenticationComboBox->findData(authValue);
    ui->authenticationComboBox->setCurrentIndex(
        authIndex >= 0
            ? authIndex
            : qBound(0, authValue, ui->authenticationComboBox->count() - 1));
    ui->usernameEdit->setText(profile.username);
    restoreClientIdentity(profile);
    _pendingSecurityPolicy = profile.securityPolicy;
    _pendingSecurityMode = profile.securityMode;

    if (profile.sessionTimeoutMs > 0)
        ui->sessionTimeoutSpinBox->setValue(profile.sessionTimeoutMs);
    if (profile.connectTimeoutMs > 0)
        ui->connectTimeoutSpinBox->setValue(profile.connectTimeoutMs);
    if (profile.secureChannelLifetimeMs > 0)
        ui->secureChannelLifetimeSpinBox->setValue(profile.secureChannelLifetimeMs);
    if (profile.endpointTimeoutMs > 0)
        ui->endpointTimeoutSpinBox->setValue(profile.endpointTimeoutMs);
    if (profile.requestTimeoutMs > 0)
        ui->requestTimeoutSpinBox->setValue(profile.requestTimeoutMs);
    if (profile.maxMessageSizeBytes > 0)
        ui->maxMessageSizeSpinBox->setValue(profile.maxMessageSizeBytes);

    updateAuthenticationFields();
}

///
/// \brief Returns the entered username password.
/// \return Username password.
///
QString ConnectionDialog::password() const
{
    return ui->passwordEdit->text();
}

///
/// \brief Reports whether the entered password should be kept in the credential store.
/// \return True when the user asked to be remembered.
///
bool ConnectionDialog::rememberCredentials() const
{
    return ui->rememberCheckBox->isEnabled() && ui->rememberCheckBox->isChecked();
}

///
/// \brief Returns the password for the imported private key.
/// \return Imported private key password.
///
QString ConnectionDialog::privateKeyPassword() const
{
    return ui->privateKeyPasswordEdit->text();
}

///
/// \brief Clears stale discovery results (endpoints, server certificate, status) for a new URL.
/// \param keepSelection Preserve the saved policy and mode while refreshing the endpoint list.
///
void ConnectionDialog::resetDiscovery(bool keepSelection)
{
    if (!keepSelection) {
        _pendingSecurityPolicy.clear();
        _pendingSecurityMode = -1;
    }
    ui->endpointsWidget->clear();
    ui->serverCertificateWidget->clear();
    ui->statusIconLabel->setIcon(QStringLiteral("disconnected"), QSize(16, 16));
    ui->statusLabel->setText(tr("Disconnected"));
}

///
/// \brief Starts endpoint discovery for the entered URL.
///
void ConnectionDialog::discoverEndpoints()
{
    if (_discoveringEndpoints)
        return;
    if (!_service) {
        _connectAfterDiscovery = false;
        MessageBoxDialog::critical(this, tr("OPC UA Unavailable"),
                                   tr("The OPC UA backend is unavailable."));
        return;
    }
    saveLastEndpointUrl();
    const QString url = ui->discoveryUrlComboBox->currentText();
    const ConnectionProfile settings = profile();
    resetDiscovery(true);
    ui->statusLabel->setText(tr("Discovering endpoints..."));
    beginEndpointDiscovery();
    _service->discoverEndpoints(url, settings.backend, settings.endpointTimeoutMs);
}

///
/// \brief Browses a discovery server and adopts the endpoint the user picks there.
///
void ConnectionDialog::findServers()
{
    if (_discoveringEndpoints)
        return;
    if (!_service) {
        MessageBoxDialog::critical(this, tr("OPC UA Unavailable"),
                                   tr("The OPC UA backend is unavailable."));
        return;
    }

    const ConnectionProfile settings = profile();
    // Both dialogs receive GetEndpoints results from the same backend signal.
    disconnect(_service, &OpcUaBackend::endpointsDiscovered,
               this, &ConnectionDialog::handleEndpoints);

    FindServersDialog dialog(this);
    dialog.setBackend(_service);
    dialog.setRequestDefaults(settings.backend, settings.endpointTimeoutMs);
    const int result = dialog.exec();

    connect(_service, &OpcUaBackend::endpointsDiscovered,
            this, &ConnectionDialog::handleEndpoints);

    if (result != QDialog::Accepted)
        return;

    const EndpointInfo endpoint = dialog.selectedEndpoint();
    {
        const QSignalBlocker blocker(ui->discoveryUrlComboBox);
        ui->discoveryUrlComboBox->setEditText(endpoint.endpointUrl);
    }
    _lastEnteredEndpointUrl = endpoint.endpointUrl;
    _pendingSecurityPolicy = endpoint.securityPolicy;
    _pendingSecurityMode = endpoint.securityModeValue;
    discoverEndpoints();
}

///
/// \brief Shows the discovery result and, when queued, continues to connect.
/// \param endpoints Discovered endpoints.
/// \param error Discovery error.
///
void ConnectionDialog::handleEndpoints(QList<EndpointInfo> endpoints, const QString &error)
{
    endEndpointDiscovery();
    if (!error.isEmpty()) {
        _connectAfterDiscovery = false;
        _pendingSecurityPolicy.clear();
        _pendingSecurityMode = -1;
        ui->statusLabel->setText(error);
        return;
    }
    ui->endpointsWidget->setEndpoints(endpoints);
    if (_pendingSecurityMode >= 0) {
        ui->endpointsWidget->selectEndpoint(_pendingSecurityPolicy, _pendingSecurityMode);
        _pendingSecurityPolicy.clear();
        _pendingSecurityMode = -1;
    }
    if (endpoints.isEmpty()) {
        _connectAfterDiscovery = false;
        ui->statusLabel->setText(tr("No endpoints discovered."));
        return;
    }
    ui->statusLabel->setText(tr("%1 endpoints discovered.").arg(endpoints.size()));
    ui->statusIconLabel->setIcon(QStringLiteral("check-circle"), QSize(16, 16));
    if (_connectAfterDiscovery) {
        _connectAfterDiscovery = false;
        validateAndAccept();
    }
}

///
/// \brief Prevents competing discovery requests and shows the wait cursor.
///
void ConnectionDialog::beginEndpointDiscovery()
{
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    _discoveringEndpoints = true;
    ui->getEndpointsButton->setEnabled(false);
    ui->connectButton->setEnabled(false);
    ui->discoveryUrlComboBox->setEnabled(false);
}

///
/// \brief Restores the connection controls and cursor after endpoint discovery.
///
void ConnectionDialog::endEndpointDiscovery()
{
    if (!_discoveringEndpoints)
        return;
    QGuiApplication::restoreOverrideCursor();
    _discoveringEndpoints = false;
    ui->getEndpointsButton->setEnabled(true);
    ui->connectButton->setEnabled(true);
    ui->discoveryUrlComboBox->setEnabled(true);
}

///
/// \brief Shows the selected endpoint's certificate and rebuilds the authentication choices.
///
void ConnectionDialog::updateEndpointSelection()
{
    if (!ui->endpointsWidget->hasSelection())
        return;
    const EndpointInfo endpoint = ui->endpointsWidget->currentEndpoint();
    ui->serverCertificateWidget->setCertificate(endpoint.serverCertificate);
    _selectedSecurityModeValue = endpoint.securityModeValue;
    const auto type = PkiManager::keyTypeForPolicy(endpoint.securityPolicy);
    if (_keyType != type)
        selectClientIdentity(type);
    // The list is rebuilt from the tokens this endpoint advertises, so the choice is carried
    // over by what it means, not by where it sat: the offered methods differ per endpoint.
    const int previousAuthentication = currentAuthentication();
    ui->authenticationComboBox->clear();
    if (endpoint.supportsAnonymous)
        ui->authenticationComboBox->addItem(tr("Anonymous"),
                                            static_cast<int>(ConnectionProfile::Authentication::Anonymous));
    if (endpoint.supportsUsername)
        ui->authenticationComboBox->addItem(tr("Username/Password"),
                                            static_cast<int>(ConnectionProfile::Authentication::Username));
    if (endpoint.supportsCertificate)
        ui->authenticationComboBox->addItem(tr("Certificate"),
                                            static_cast<int>(ConnectionProfile::Authentication::Certificate));
    const int carriedOver = ui->authenticationComboBox->findData(previousAuthentication);
    ui->authenticationComboBox->setCurrentIndex(qMax(0, carriedOver));
    updateAuthenticationFields();
}

///
/// \brief Shows the fields the chosen authentication needs and follows the security mode.
///
/// Anonymous asks for nothing, so instead of credential fields it gets a page that explains
/// what connecting without them means. The stack keeps the height of its tallest page, so the
/// dialog below the group box stays where it is while the mode changes.
///
void ConnectionDialog::updateAuthenticationFields()
{
    const int authentication = currentAuthentication();
    const bool username = authentication
        == static_cast<int>(ConnectionProfile::Authentication::Username);
    const bool certificate = authentication
        == static_cast<int>(ConnectionProfile::Authentication::Certificate);
    QWidget *panel = ui->anonymousPanel;
    if (certificate)
        panel = ui->certificatePanel;
    else if (username)
        panel = ui->usernamePanel;
    ui->authStack->setCurrentWidget(panel);

    ui->usernameEdit->setEnabled(username);
    ui->passwordEdit->setEnabled(username);
    // Only a user password can be stored: the backend refuses encrypted private keys, so a
    // key password would be useless on the next connection anyway.
    ui->rememberCheckBox->setEnabled(username);

    const int labelColumn = ui->authenticationLabel->sizeHint().width();
    ui->authenticationLayout->setColumnMinimumWidth(0, labelColumn);
    ui->usernameLayout->setColumnMinimumWidth(0, labelColumn);
    ui->certificateLayout->setColumnMinimumWidth(0, labelColumn);

    // Both certificate cards stay available regardless of the security mode: the client one can
    // still be imported, generated or inspected, and an endpoint without security still advertises
    // a server certificate worth looking at. Only trusting it depends on a secure channel, as
    // nothing validates the certificate without one.
    _secureChannel = certificate || _selectedSecurityModeValue > 1;
    updateServerTrustState();
}

///
/// \brief Styles the trust section and aligns it with the certificate card's caption column.
///
/// The section lives outside CertificateSummaryWidget, so its caption only lines up with the
/// Subject/Issuer/Valid rows when it borrows the widest caption's width.
///
void ConnectionDialog::setupServerTrustSection()
{
    ui->serverTrustIcon->setIcon(QStringLiteral("check-circle"), QSize(18, 18));
    ui->serverTrustCaption->setStyleSheet(
        QStringLiteral("color: %1;").arg(AppColors::caption().name()));

    int captionColumn = 0;
    const QList<QLabel *> captions = ui->serverCertificateWidget->findChildren<QLabel *>();
    for (const QLabel *caption : captions) {
        if (caption->property("certCaption").toBool())
            captionColumn = qMax(captionColumn, caption->sizeHint().width());
    }
    ui->serverTrustLayout->setColumnMinimumWidth(0, captionColumn);

    updateServerTrustState();
}

///
/// \brief Returns the server certificate of the selected endpoint.
/// \return DER-encoded server certificate, or an empty array when nothing is selected.
///
QByteArray ConnectionDialog::selectedServerCertificate() const
{
    return ui->endpointsWidget->hasSelection()
        ? ui->endpointsWidget->currentEndpoint().serverCertificate
        : QByteArray();
}

///
/// \brief Reports whether a certificate is stored in the trust list.
/// \param certificate DER-encoded certificate.
/// \return True when the trust list holds this certificate.
///
bool ConnectionDialog::isTrusted(const QByteArray &certificate) const
{
    if (certificate.isEmpty())
        return false;

    PkiManager pki;
    const QString wanted = PkiManager::fingerprint(certificate);
    const QList<QByteArray> trusted = pki.certificates(PkiManager::Category::Trusted);
    return std::any_of(trusted.cbegin(), trusted.cend(), [&wanted](const QByteArray &stored) {
        return PkiManager::fingerprint(stored) == wanted;
    });
}

///
/// \brief Shows whether the selected server certificate is in the trust list, and offers the
///        matching action.
/// \note The whole section hides without a certificate to reason about: an unsecured channel
///       never validates one, so neither the state nor the policy applies.
///
void ConnectionDialog::updateServerTrustState()
{
    const QByteArray certificate = selectedServerCertificate();
    const bool applicable = _secureChannel && !certificate.isEmpty();
    const bool trusted = isTrusted(certificate);

    ui->serverTrustLine->setVisible(applicable);
    ui->serverTrustSection->setVisible(applicable);
    if (!applicable)
        return;

    ui->serverTrustIcon->setVisible(trusted);
    ui->serverTrustStatusLabel->setText(trusted ? tr("In trust list") : tr("Not in trust list"));
    ui->serverTrustStatusLabel->setStyleSheet(
        QStringLiteral("color: %1; font-weight: 600;")
            .arg(trusted ? AppColors::statusSuccess().name() : AppColors::statusWarning().name()));
    ui->serverTrustButton->setText(trusted ? tr("Remove from trust list") : tr("Trust"));

    // A certificate outside its validity period keeps failing validation, so trusting it would
    // change nothing. Removing one stays available, as the trust list still needs cleaning up.
    const bool withinValidity =
        CertificateInfo::fromDer(certificate).status == CertificateInfo::Status::Valid;
    ui->serverTrustButton->setEnabled(trusted || withinValidity);
    ui->serverTrustButton->setToolTip(
        trusted || withinValidity
            ? QString()
            : tr("The server certificate is outside its validity period. Trusting it would not "
                 "help: it would still fail validation on every connection."));
}

///
/// \brief Prompts for a client certificate, private key, and optional key password.
///
void ConnectionDialog::chooseClientCertificate()
{
    const QString certificate = QFileDialog::getOpenFileName(
        this, tr("Select Client Certificate"), QString(),
        tr("Certificates (*.der *.pem *.crt);;All Files (*)"));
    if (certificate.isEmpty())
        return;
    const QString key = QFileDialog::getOpenFileName(
        this, tr("Select Private Key"), QString(),
        tr("Private Keys (*.pem *.key);;All Files (*)"));
    if (key.isEmpty())
        return;
    QString error;
    if (!PkiManager::validateClientCertificate(certificate, key, _keyType, &error)) {
        MessageBoxDialog::warning(this, tr("Client Certificate"), error, DialogButtonBox::Ok);
        return;
    }
    _importedIdentities.insert(_keyType, {certificate, key});
    selectImportedClientCertificate(certificate, key);
}

///
/// \brief Restores a saved identity without substituting it for other key families.
///
void ConnectionDialog::restoreClientIdentity(const ConnectionProfile &profile)
{
    const auto type = PkiManager::keyTypeForPolicy(profile.securityPolicy);
    _importedIdentities.clear();
    if (!profile.clientCertificateFile.isEmpty() && !profile.privateKeyFile.isEmpty())
        _importedIdentities.insert(type, {profile.clientCertificateFile, profile.privateKeyFile});
    selectClientIdentity(type);
}

///
/// \brief Lists local identities even before endpoint discovery or first generation.
///
void ConnectionDialog::refreshClientIdentities()
{
    auto *combo = ui->clientCertificateComboBox;
    const QSignalBlocker blocker(combo);
    combo->clear();
    using Type = PkiManager::KeyType;
    const QPair<Type, QString> choices[] = {
        {Type::Rsa, QStringLiteral("RSA")},
        {Type::P256, QStringLiteral("EC P-256")},
        {Type::P384, QStringLiteral("EC P-384")},
    };
    PkiManager pki;
    for (const auto &[type, name] : choices) {
        QString path;
        QString label = name;
        if (pki.clientCertificatePaths(&path, nullptr, type))
            label += QStringLiteral(" (%1)").arg(QFileInfo(path).fileName());
        combo->addItem(label, int(type));
    }
    combo->addItem(tr("Imported certificate"));
}

///
/// \brief A manual choice of a local identity takes precedence over a saved external file.
///
void ConnectionDialog::changeClientIdentity()
{
    const auto data = ui->clientCertificateComboBox->currentData();
    if (data.isValid()) {
        selectClientIdentity(static_cast<PkiManager::KeyType>(data.toInt()), true);
        return;
    }
    if (ui->endpointsWidget->hasSelection())
        _keyType = PkiManager::keyTypeForPolicy(ui->endpointsWidget->currentEndpoint().securityPolicy);
    const auto files = _importedIdentities.value(_keyType);
    selectImportedClientCertificate(files.first, files.second);
}

///
/// \brief Uses a saved identity for automatic selection or the local PKI for manual selection.
///
void ConnectionDialog::selectClientIdentity(PkiManager::KeyType type, bool localOnly)
{
    _keyType = type;
    ui->privateKeyPasswordEdit->clear();
    auto *combo = ui->clientCertificateComboBox;
    combo->setItemText(combo->count() - 1, tr("Imported certificate"));
    const auto files = _importedIdentities.value(type);
    QString cert, key;
    PkiManager().clientCertificatePaths(&cert, &key, type);
    if (!localOnly && !files.first.isEmpty() && files != qMakePair(cert, key)) {
        selectImportedClientCertificate(files.first, files.second);
        return;
    }
    _clientCertificateFile = cert;
    _privateKeyFile = key;
    selectLocalClientCertificate();
}

///
/// \brief Keeps an explicitly selected pair available when switching endpoints.
///
void ConnectionDialog::selectImportedClientCertificate(const QString &certificate, const QString &key)
{
    const QSignalBlocker certBlocker(ui->certificateEdit);
    const QSignalBlocker keyBlocker(ui->privateKeyEdit);
    ui->certificateEdit->setText(certificate);
    ui->privateKeyEdit->setText(key);
    _clientCertificateFile = certificate;
    _privateKeyFile = key;
    ui->privateKeyPasswordEdit->clear();
    auto *combo = ui->clientCertificateComboBox;
    const QSignalBlocker blocker(combo);
    combo->setCurrentIndex(combo->count() - 1);
    combo->setItemText(combo->currentIndex(), certificate.isEmpty()
        ? tr("Imported certificate") : QFileInfo(certificate).fileName());
    updateClientCertificateAction();
    updateClientCertificate();
}

///
/// \brief Browses for the certificate used by certificate authentication.
///
void ConnectionDialog::browseCertificateAuthCertificate()
{
    const QString certificate = QFileDialog::getOpenFileName(
        this, tr("Select Client Certificate"), _clientCertificateFile,
        tr("Certificates (*.der *.pem *.crt);;All Files (*)"));
    if (certificate.isEmpty())
        return;
    ui->certificateEdit->setText(certificate);
}

///
/// \brief Browses for the private key used by certificate authentication.
///
void ConnectionDialog::browseCertificateAuthPrivateKey()
{
    const QString key = QFileDialog::getOpenFileName(
        this, tr("Select Private Key"), _privateKeyFile,
        tr("Private Keys (*.pem *.key);;All Files (*)"));
    if (key.isEmpty())
        return;
    ui->privateKeyEdit->setText(key);
    ui->privateKeyPasswordEdit->clear();
}

///
/// \brief Generates a self-signed client certificate and selects it.
///
void ConnectionDialog::generateClientCertificate()
{
    PkiManager pki;
    QString error;
    if (!pki.generateClientCertificate(
            PkiManager::clientCertificateCommonName(),
            PkiManager::applicationUri(),
            &_clientCertificateFile, &_privateKeyFile, &error, _keyType)) {
        MessageBoxDialog::critical(this, tr("Certificate Generation Failed"), error);
        return;
    }
    _importedIdentities.remove(_keyType);
    ui->privateKeyPasswordEdit->clear();
    refreshClientIdentities();
    selectLocalClientCertificate();
}

///
/// \brief Generates or imports a client certificate depending on the selected mode.
///
void ConnectionDialog::handleClientCertificateAction()
{
    if (ui->clientCertificateComboBox->currentData().isValid())
        generateClientCertificate();
    else
        chooseClientCertificate();
}

///
/// \brief Opens the configured client certificate details.
///
void ConnectionDialog::viewClientCertificateDetails()
{
    showCertificateDetails(ui->clientCertificateWidget->certificate(), _clientCertificateFile);
}

///
/// \brief Opens the selected endpoint's server certificate details.
///
void ConnectionDialog::viewServerCertificateDetails()
{
    showCertificateDetails(ui->serverCertificateWidget->certificate());
}

///
/// \brief Adds the selected server certificate to the trust list, or removes it from there.
///
/// Both directions change what the client accepts on every future connection, so each is
/// confirmed first. Removal withdraws trust the user granted earlier, so it warns rather
/// than merely asks.
///
void ConnectionDialog::toggleServerCertificateTrust()
{
    const QByteArray certificate = selectedServerCertificate();
    if (certificate.isEmpty())
        return;

    const bool trusted = isTrusted(certificate);
    const QString subject = CertificateInfo::fromDer(certificate).subject;
    const DialogButtonBox::StandardButton answer = trusted
        ? MessageBoxDialog::warning(
              this, tr("Remove from Trust List"),
              tr("Remove the certificate of \"%1\" from the trust list?").arg(subject),
              DialogButtonBox::Yes | DialogButtonBox::No, DialogButtonBox::No)
        : MessageBoxDialog::question(
              this, tr("Trust Server Certificate"),
              tr("Add the certificate of \"%1\" to the trust list?").arg(subject),
              DialogButtonBox::Yes | DialogButtonBox::No, DialogButtonBox::No);
    if (answer != DialogButtonBox::Yes)
        return;

    PkiManager pki;
    QString error;
    const bool changed = trusted ? pki.removeCertificate(certificate, &error)
                                 : pki.trustServerCertificate(certificate, &error);
    if (!changed) {
        MessageBoxDialog::critical(this, tr("Trust List Failed"), error);
        return;
    }
    updateServerTrustState();
}

///
/// \brief Opens the trust store manager and picks up any change it made to the trust list.
///
void ConnectionDialog::manageTrustList()
{
    CertificatesDialog dialog(this);
    if (dialog.exec() == QDialog::Accepted) {
        const bool local = ui->clientCertificateComboBox->currentData().isValid();
        refreshClientIdentities();
        selectClientIdentity(_keyType, local);
    }
    updateServerTrustState();
}

///
/// \brief Validates the profile (discovering or generating a certificate first) before accepting.
///
void ConnectionDialog::validateAndAccept()
{
    if (!ui->endpointsWidget->hasSelection()) {
        _connectAfterDiscovery = true;
        discoverEndpoints();
        return;
    }
    const ConnectionProfile selectedProfile = profile();
    const auto requiredType = PkiManager::keyTypeForPolicy(selectedProfile.securityPolicy);
    if (selectedProfile.securityMode > 1 && requiredType != _keyType) {
        const auto *combo = ui->clientCertificateComboBox;
        MessageBoxDialog::warning(this, tr("Client Certificate"),
                                  tr("Select %1 for this endpoint.").arg(combo->itemText(combo->findData(int(requiredType)))),
                                  DialogButtonBox::Ok);
        return;
    }
    if (ConnectionProfileValidator::validate(selectedProfile)
        == ConnectionProfileValidator::Error::MissingClientCertificate) {
        if (!_clientCertificateFile.isEmpty() || !_privateKeyFile.isEmpty()
            || !ui->clientCertificateComboBox->currentData().isValid()) {
            MessageBoxDialog::warning(this, tr("Client Certificate"),
                                      tr("Select both a client certificate and its private key."),
                                      DialogButtonBox::Ok);
            return;
        }
        generateClientCertificate();
        if (_clientCertificateFile.isEmpty() || _privateKeyFile.isEmpty())
            return;
    }
    if (ConnectionProfileValidator::validate(profile())
        == ConnectionProfileValidator::Error::MissingUsername) {
        MessageBoxDialog::warning(this, tr("Missing Username"),
                                  tr("Enter a username for this endpoint."),
                                  DialogButtonBox::Ok);
        return;
    }
    QString error;
    if (_secureChannel && !PkiManager::validateClientCertificate(
            _clientCertificateFile, _privateKeyFile, _keyType, &error)) {
        MessageBoxDialog::warning(this, tr("Client Certificate"), error, DialogButtonBox::Ok);
        return;
    }
    saveSessionDefaults();
    accept();
}

///
/// \brief Persists the last entered endpoint URL and refreshes the history combo box.
///
void ConnectionDialog::saveLastEndpointUrl()
{
    const QString endpointUrl = _lastEnteredEndpointUrl.trimmed();
    if (endpointUrl.isEmpty())
        return;

    _endpointHistoryStore.save(endpointUrl);
    const QStringList endpointHistory = _endpointHistoryStore.history();

    const QSignalBlocker blocker(ui->discoveryUrlComboBox);
    ui->discoveryUrlComboBox->setHistory(endpointHistory);
    ui->discoveryUrlComboBox->setEditText(endpointUrl);
}

///
/// \brief Forgets an endpoint URL the user removed from the history combo box.
/// \param endpointUrl URL that was removed.
///
void ConnectionDialog::forgetEndpointUrl(const QString &endpointUrl)
{
    _endpointHistoryStore.remove(endpointUrl);
    _lastEnteredEndpointUrl = ui->discoveryUrlComboBox->currentText();
    resetDiscovery();
}

///
/// \brief Clears external file fields when switching to a local identity.
///
void ConnectionDialog::selectLocalClientCertificate()
{
    const QSignalBlocker certBlocker(ui->certificateEdit);
    const QSignalBlocker keyBlocker(ui->privateKeyEdit);
    ui->certificateEdit->clear();
    ui->privateKeyEdit->clear();
    auto *combo = ui->clientCertificateComboBox;
    const QSignalBlocker blocker(combo);
    combo->setCurrentIndex(combo->findData(int(_keyType)));
    updateClientCertificateAction();
    updateClientCertificate();
}

///
/// \brief Reads the selected client certificate file and shows its details.
///
void ConnectionDialog::updateClientCertificate()
{
    QByteArray data;
    if (!_clientCertificateFile.isEmpty()) {
        QFile file(_clientCertificateFile);
        if (file.open(QIODevice::ReadOnly))
            data = file.readAll();
    }

    QList<QSslCertificate> chain = QSslCertificate::fromData(data, QSsl::Der);
    if (chain.isEmpty())
        chain = QSslCertificate::fromData(data, QSsl::Pem);
    ui->clientCertificateWidget->setCertificate(
        chain.isEmpty() ? QByteArray() : chain.constFirst().toDer());
}

///
/// \brief Sets the certificate action button label to Generate or Import for the current mode.
///
void ConnectionDialog::updateClientCertificateAction()
{
    ui->clientCertificateViewButton->setText(
        ui->clientCertificateComboBox->currentData().isValid() ? tr("Generate...") : tr("Import..."));
}

///
/// \brief Opens a read-only certificate details dialog.
/// \param certificate DER-encoded certificate to show.
/// \param certificatePath Path of the source certificate file, or empty when unavailable.
///
void ConnectionDialog::showCertificateDetails(const QByteArray &certificate,
                                              const QString &certificatePath)
{
    if (certificate.isEmpty())
        return;

    CertificateDetailsDialog dialog(this);
    dialog.setCertificate(certificate, certificatePath);
    dialog.exec();
}

#include "moc_connectiondialog.cpp"
