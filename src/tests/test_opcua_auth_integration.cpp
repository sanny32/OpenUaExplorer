// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file test_opcua_auth_integration.cpp
/// \brief Drives username and certificate authentication against a real (Python asyncua) server.
///
/// Each authentication mode gets its own server instance (tools/opcua_test_server.py),
/// so the accepted and the rejected
/// credential paths are exercised end-to-end. When Python or the asyncua package is
/// unavailable, or no OPC UA backend is installed, the tests skip themselves so they
/// stay CI-friendly.
///

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QSignalSpy>
#include <QTest>

#include "opcua/certificatetrustdecider.h"
#include "opcua/connectionprofile.h"
#include "opcua/opcuabackend.h"
#include "opcua/qtopcuabackend.h"
#include "opcua/opcuatypes.h"
#include "opcua/pkimanager.h"
#include "opcuatestserver.h"

namespace {

constexpr auto userName = "operator";
constexpr auto userPassword = "s3cret";

///
/// \brief Spins the event loop until the service reaches \a target or times out.
///
bool waitForState(const OpcUaBackend &service, OpcUaConnectionState target,
                  int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (service.state() == target)
            return true;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QTest::qWait(20);
    }
    return service.state() == target;
}

///
/// \brief Spins the event loop until a connection attempt settles, then reports success.
///
/// A rejected connection leaves the service in Disconnected with an error, so waiting for
/// Connected alone would burn the whole timeout on the negative cases.
///
bool waitForConnectionResult(const OpcUaBackend &service, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (service.state() == OpcUaConnectionState::Connected)
            return true;
        if (service.state() == OpcUaConnectionState::Disconnected
            && !service.lastError().isEmpty()) {
            return false;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QTest::qWait(20);
    }
    return false;
}

///
/// \brief Returns true when a connection error says the server refused the user token.
///
/// The backend keeps the status code of the failed connection step when the plugin reports
/// one, and falls back to the client-error description when it does not, so a refusal reads
/// either as the status name or as the translated text.
///
bool refusedTheUserToken(const QString &error)
{
    return error.contains(QStringLiteral("Access denied"))
        || error.contains(QStringLiteral("BadUserAccessDenied"))
        || error.contains(QStringLiteral("BadIdentityToken"));
}

///
/// \brief Trust decider that accepts every server certificate presented to it.
///
class AcceptingTrustDecider : public CertificateTrustDecider
{
public:
    explicit AcceptingTrustDecider(
        CertificateTrustDecision decision = CertificateTrustDecision::TrustPermanently)
        : _decision(decision)
    {
    }

    CertificateTrustDecision decide(const QByteArray &certificate, const QString &message) override
    {
        lastCertificate = certificate;
        lastMessage = message;
        return _decision;
    }

    QByteArray lastCertificate;
    QString lastMessage;

private:
    CertificateTrustDecision _decision;
};

} // namespace

///
/// \brief End-to-end authentication tests against a live asyncua server.
///
class TestOpcUaAuthIntegration : public QObject
{
    Q_OBJECT

private slots:
    void usernameAuthenticationConnectsAndReads();
    void usernameAuthenticationRejectsWrongPassword();
    void certificateAuthenticationConnectsAndReads();
    void certificateAuthenticationRejectsUntrustedCertificate();
    void expiredServerCertificateIsATrustDecision();
    void eccSecureChannel_data();
    void eccSecureChannel();

private:
    bool discoverEndpoint(OpcUaBackend &service, const QString &url,
                          EndpointInfo *endpoint, const QString &policy);
    bool generateClientCertificate(QString *certificateFile, QString *privateKeyFile);
    bool startUsernameServer(QString *skipReason);

    OpcUaTestServer _usernameServer;
};

///
/// \brief Discovers endpoints and selects the requested security policy.
/// \param service Backend to discover with.
/// \param url Discovery URL.
/// \param endpoint Receives the selected endpoint.
/// \param policy Short policy name, or None for an unsecured endpoint.
/// \return True when a matching endpoint was advertised.
///
bool TestOpcUaAuthIntegration::discoverEndpoint(OpcUaBackend &service, const QString &url,
                                                EndpointInfo *endpoint, const QString &policy)
{
    QSignalSpy discoverSpy(&service, &OpcUaBackend::endpointsDiscovered);
    service.discoverEndpoints(url, QStringLiteral("open62541"), 10000);
    if (!discoverSpy.wait(15000))
        return false;
    const QList<QVariant> arguments = discoverSpy.takeFirst();
    if (!arguments.at(1).toString().isEmpty())
        return false;

    const auto endpoints = arguments.at(0).value<QList<EndpointInfo>>();
    const QString uri = QStringLiteral("http://opcfoundation.org/UA/SecurityPolicy#") + policy;
    const int mode = policy == QStringLiteral("None") ? 1 : 3;
    for (const EndpointInfo &candidate : endpoints) {
        if (candidate.securityPolicy == uri && candidate.securityModeValue == mode) {
            *endpoint = candidate;
            return true;
        }
    }
    return false;
}

///
/// \brief Creates the client key pair the certificate tests authenticate with.
/// \param certificateFile Receives the generated DER certificate path.
/// \param privateKeyFile Receives the generated PEM private key path.
/// \return True when the key pair was created.
///
bool TestOpcUaAuthIntegration::generateClientCertificate(QString *certificateFile,
                                                         QString *privateKeyFile)
{
    PkiManager pki;
    QString error;
    const bool generated = pki.generateClientCertificate(PkiManager::clientCertificateCommonName(),
                                                         PkiManager::applicationUri(),
                                                         certificateFile, privateKeyFile, &error);
    if (!generated)
        qWarning("%s", qPrintable(error));
    return generated;
}

///
/// \brief Starts the username-only server on first use and keeps it for the following tests.
/// \param skipReason Receives the reason the server could not be started.
/// \return True when the server is running.
///
bool TestOpcUaAuthIntegration::startUsernameServer(QString *skipReason)
{
    if (!_usernameServer.endpoint().isEmpty())
        return true;
    return _usernameServer.start({QStringLiteral("--port"), QStringLiteral("48402"),
                                  QStringLiteral("--user"), QLatin1String(userName),
                                  QStringLiteral("--password"), QLatin1String(userPassword)},
                                 skipReason);
}

///
/// \brief Connects with the credentials the server accepts and reads the test variable.
///
void TestOpcUaAuthIntegration::usernameAuthenticationConnectsAndReads()
{
    QtOpcUaBackend service;
    if (!service.isAvailable())
        QSKIP("No OPC UA backend is available.");

    QString skipReason;
    if (!startUsernameServer(&skipReason))
        QSKIP(qPrintable(skipReason));

    EndpointInfo endpoint;
    QVERIFY2(discoverEndpoint(service, _usernameServer.endpoint(), &endpoint, QStringLiteral("None")),
             "No unsecured endpoint was advertised.");
    QVERIFY2(endpoint.supportsUsername, "The endpoint does not advertise the username token.");
    QVERIFY2(!endpoint.supportsAnonymous, "The endpoint still advertises the anonymous token.");

    ConnectionProfile profile;
    profile.endpointUrl = endpoint.endpointUrl;
    profile.securityPolicy = endpoint.securityPolicy;
    profile.securityMode = endpoint.securityModeValue;
    profile.authentication = ConnectionProfile::Authentication::Username;
    profile.username = QLatin1String(userName);
    service.connectToEndpoint(profile, QLatin1String(userPassword), QString());
    QVERIFY2(waitForState(service, OpcUaConnectionState::Connected, 15000),
             qPrintable(service.lastError()));

    QSignalSpy readSpy(&service, &OpcUaBackend::dataValuesReady);
    service.readValues({_usernameServer.nodeId()});
    QVERIFY(readSpy.wait(15000));
    const auto values = readSpy.takeFirst().at(0).value<QVector<OpcUaDataValue>>();
    QCOMPARE(values.size(), 1);
    QCOMPARE(values.first().value.toDouble(), 42.0);

    service.disconnectFromEndpoint();
    QVERIFY(waitForState(service, OpcUaConnectionState::Disconnected, 10000));
}

///
/// \brief Verifies a wrong password never reaches the Connected state.
///
void TestOpcUaAuthIntegration::usernameAuthenticationRejectsWrongPassword()
{
    QtOpcUaBackend service;
    if (!service.isAvailable())
        QSKIP("No OPC UA backend is available.");

    QString skipReason;
    if (!startUsernameServer(&skipReason))
        QSKIP(qPrintable(skipReason));

    EndpointInfo endpoint;
    QVERIFY2(discoverEndpoint(service, _usernameServer.endpoint(), &endpoint, QStringLiteral("None")),
             "No unsecured endpoint was advertised.");

    ConnectionProfile profile;
    profile.endpointUrl = endpoint.endpointUrl;
    profile.securityPolicy = endpoint.securityPolicy;
    profile.securityMode = endpoint.securityModeValue;
    profile.authentication = ConnectionProfile::Authentication::Username;
    profile.username = QLatin1String(userName);
    service.connectToEndpoint(profile, QStringLiteral("wrong-password"), QString());
    QVERIFY2(!waitForConnectionResult(service, 10000),
             "The server accepted a wrong password.");
    QVERIFY2(refusedTheUserToken(service.lastError()), qPrintable(service.lastError()));
}

///
/// \brief Connects over a secured channel with an X509 user token the server trusts.
///
void TestOpcUaAuthIntegration::certificateAuthenticationConnectsAndReads()
{
    QtOpcUaBackend service;
    if (!service.isAvailable())
        QSKIP("No OPC UA backend is available.");

    QString certificateFile;
    QString privateKeyFile;
    QVERIFY(generateClientCertificate(&certificateFile, &privateKeyFile));

    OpcUaTestServer server;
    QString skipReason;
    if (!server.start({QStringLiteral("--port"), QStringLiteral("48404"),
                       QStringLiteral("--certificate-auth"),
                       QStringLiteral("--client-certificate"), certificateFile},
                      &skipReason)) {
        QSKIP(qPrintable(skipReason));
    }

    AcceptingTrustDecider decider;
    service.setCertificateTrustDecider(&decider);

    EndpointInfo endpoint;
    QVERIFY2(discoverEndpoint(service, server.endpoint(), &endpoint, QStringLiteral("Basic256Sha256")),
             "No Basic256Sha256 SignAndEncrypt endpoint was advertised.");
    QVERIFY2(endpoint.supportsCertificate, "The endpoint does not advertise the X509 token.");
    QVERIFY2(!endpoint.supportsAnonymous, "The endpoint still advertises the anonymous token.");

    ConnectionProfile profile;
    profile.endpointUrl = endpoint.endpointUrl;
    profile.securityPolicy = endpoint.securityPolicy;
    profile.securityMode = endpoint.securityModeValue;
    profile.authentication = ConnectionProfile::Authentication::Certificate;
    profile.clientCertificateFile = certificateFile;
    profile.privateKeyFile = privateKeyFile;
    service.connectToEndpoint(profile, QString(), QString());
    QVERIFY2(waitForState(service, OpcUaConnectionState::Connected, 20000),
             qPrintable(service.lastError()));
    QVERIFY2(!decider.lastCertificate.isEmpty(),
             "The server certificate was never presented for a trust decision.");

    QSignalSpy readSpy(&service, &OpcUaBackend::dataValuesReady);
    service.readValues({server.nodeId()});
    QVERIFY(readSpy.wait(15000));
    const auto values = readSpy.takeFirst().at(0).value<QVector<OpcUaDataValue>>();
    QCOMPARE(values.size(), 1);
    QCOMPARE(values.first().value.toDouble(), 42.0);

    service.disconnectFromEndpoint();
    QVERIFY(waitForState(service, OpcUaConnectionState::Disconnected, 10000));
}

///
/// \brief Verifies a client certificate outside the server allow-list never connects.
///
void TestOpcUaAuthIntegration::certificateAuthenticationRejectsUntrustedCertificate()
{
    QtOpcUaBackend service;
    if (!service.isAvailable())
        QSKIP("No OPC UA backend is available.");

    QString certificateFile;
    QString privateKeyFile;
    QVERIFY(generateClientCertificate(&certificateFile, &privateKeyFile));

    // The server secures itself but trusts no client certificate at all.
    OpcUaTestServer server;
    QString skipReason;
    if (!server.start({QStringLiteral("--port"), QStringLiteral("48405"),
                       QStringLiteral("--certificate-auth")},
                      &skipReason)) {
        QSKIP(qPrintable(skipReason));
    }

    AcceptingTrustDecider decider;
    service.setCertificateTrustDecider(&decider);

    EndpointInfo endpoint;
    QVERIFY2(discoverEndpoint(service, server.endpoint(), &endpoint, QStringLiteral("Basic256Sha256")),
             "No Basic256Sha256 SignAndEncrypt endpoint was advertised.");

    ConnectionProfile profile;
    profile.endpointUrl = endpoint.endpointUrl;
    profile.securityPolicy = endpoint.securityPolicy;
    profile.securityMode = endpoint.securityModeValue;
    profile.authentication = ConnectionProfile::Authentication::Certificate;
    profile.clientCertificateFile = certificateFile;
    profile.privateKeyFile = privateKeyFile;
    service.connectToEndpoint(profile, QString(), QString());
    QVERIFY2(!waitForConnectionResult(service, 15000),
             "The server accepted an untrusted client certificate.");

    // The client trusts the server certificate through the decider above, so the
    // connection must fail on the user token rather than on channel validation.
    QVERIFY2(refusedTheUserToken(service.lastError()), qPrintable(service.lastError()));
}

///
/// \brief Verifies an expired server certificate reaches the trust decision instead of failing.
///
/// A certificate that is untrusted is only one of the ways validation fails. When it fails on
/// its validity period instead, the client must still present it as a trust decision and honour
/// a temporary trust, which is what UaExpert does and what the Qt OpcUa backend does not do on
/// its own.
///
void TestOpcUaAuthIntegration::expiredServerCertificateIsATrustDecision()
{
    QtOpcUaBackend service;
    if (!service.isAvailable())
        QSKIP("No OPC UA backend is available.");

    QString certificateFile;
    QString privateKeyFile;
    QVERIFY(generateClientCertificate(&certificateFile, &privateKeyFile));

    OpcUaTestServer server;
    QString skipReason;
    if (!server.start({QStringLiteral("--port"), QStringLiteral("48406"),
                       QStringLiteral("--certificate-auth"),
                       QStringLiteral("--expired-certificate"),
                       QStringLiteral("--client-certificate"), certificateFile},
                      &skipReason)) {
        QSKIP(qPrintable(skipReason));
    }

    AcceptingTrustDecider initialTrust;
    service.setCertificateTrustDecider(&initialTrust);

    EndpointInfo endpoint;
    QVERIFY2(discoverEndpoint(service, server.endpoint(), &endpoint, QStringLiteral("Basic256Sha256")),
             "No Basic256Sha256 SignAndEncrypt endpoint was advertised.");

    ConnectionProfile profile;
    profile.endpointUrl = endpoint.endpointUrl;
    profile.securityPolicy = endpoint.securityPolicy;
    profile.securityMode = endpoint.securityModeValue;
    profile.authentication = ConnectionProfile::Authentication::Certificate;
    profile.clientCertificateFile = certificateFile;
    profile.privateKeyFile = privateKeyFile;
    service.connectToEndpoint(profile, QString(), QString());
    QVERIFY2(waitForState(service, OpcUaConnectionState::Connected, 20000),
             qPrintable(service.lastError()));

    // open62541 1.5 checks validity dates only after the chain is trusted.
    QVERIFY2(initialTrust.lastMessage.contains(QStringLiteral("BadCertificateUntrusted")),
             qPrintable(initialTrust.lastMessage));
    service.disconnectFromEndpoint();
    QVERIFY(waitForState(service, OpcUaConnectionState::Disconnected, 10000));

    AcceptingTrustDecider decider(CertificateTrustDecision::TrustOnce);
    service.setCertificateTrustDecider(&decider);
    service.connectToEndpoint(profile, QString(), QString());
    QVERIFY2(waitForState(service, OpcUaConnectionState::Connected, 20000),
             qPrintable(service.lastError()));
    QCOMPARE(decider.lastCertificate, initialTrust.lastCertificate);
    QVERIFY2(!decider.lastCertificate.isEmpty(),
             "The expired server certificate was never presented for a trust decision.");
    QVERIFY2(decider.lastMessage.contains(QStringLiteral("Certificate validation")),
             qPrintable(decider.lastMessage));
    QVERIFY2(decider.lastMessage.contains(QStringLiteral("BadCertificateTimeInvalid")),
             qPrintable(decider.lastMessage));

    service.disconnectFromEndpoint();
    QVERIFY(waitForState(service, OpcUaConnectionState::Disconnected, 10000));
}

///
/// \brief Exercises each curve with its matching application identity.
///
void TestOpcUaAuthIntegration::eccSecureChannel_data()
{
    QTest::addColumn<QString>("policyName");
    QTest::addColumn<bool>("useRsa");
    QTest::newRow("RSA rejected") << QStringLiteral("nistP256_AesGcm") << true;
    QTest::newRow("P256") << QStringLiteral("nistP256") << false;
    QTest::newRow("AES-GCM") << QStringLiteral("nistP256_AesGcm") << false;
    QTest::newRow("ChaChaPoly") << QStringLiteral("nistP256_ChaChaPoly") << false;
    QTest::newRow("P384") << QStringLiteral("nistP384") << false;
}

///
/// \brief Requires a signed and encrypted session using the selected ECC policy.
///
void TestOpcUaAuthIntegration::eccSecureChannel()
{
    QFETCH(QString, policyName);
    const QString url = qEnvironmentVariable("OUAEXP_TEST_ECC_ENDPOINT");
    if (url.isEmpty())
        QSKIP("Set OUAEXP_TEST_ECC_ENDPOINT to a server offering the NIST ECC policies.");

    QtOpcUaBackend service;
    if (!service.isAvailable())
        QSKIP("No OPC UA backend is available.");

    AcceptingTrustDecider decider(CertificateTrustDecision::TrustOnce);
    service.setCertificateTrustDecider(&decider);
    EndpointInfo endpoint;
    const QString policy = QStringLiteral("ECC_") + policyName;
    QVERIFY2(discoverEndpoint(service, url, &endpoint, policy), qPrintable(policy));

    ConnectionProfile profile;
    profile.endpointUrl = endpoint.endpointUrl;
    profile.securityMode = endpoint.securityModeValue;
    profile.securityPolicy = endpoint.securityPolicy;
    profile.authentication = ConnectionProfile::Authentication::Anonymous;
    QFETCH(bool, useRsa);
    if (useRsa) {
        QVERIFY(generateClientCertificate(&profile.clientCertificateFile, &profile.privateKeyFile));
    } else {
        PkiManager pki;
        QString error;
        QVERIFY2(pki.generateClientCertificate(PkiManager::clientCertificateCommonName(),
                                               PkiManager::applicationUri(),
                                               &profile.clientCertificateFile, &profile.privateKeyFile,
                                               &error, PkiManager::keyTypeForPolicy(policy)),
                 qPrintable(error));
    }
    service.connectToEndpoint(profile, QString(), QString());
    const bool connected = waitForConnectionResult(service, 20000);
    if (useRsa) {
        QVERIFY(!connected);
        QCOMPARE(service.state(), OpcUaConnectionState::Disconnected);
        QVERIFY(!service.lastError().isEmpty());
        return;
    }
    QVERIFY2(connected, qPrintable(service.lastError()));
    service.disconnectFromEndpoint();
    QVERIFY(waitForState(service, OpcUaConnectionState::Disconnected, 10000));
}

QTEST_GUILESS_MAIN(TestOpcUaAuthIntegration)

#include "test_opcua_auth_integration.moc"
