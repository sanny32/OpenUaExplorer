// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file test_connectiondialog_certificates.cpp
/// \brief Tests ConnectionDialog certificate and trust behavior.
///

#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QTest>

#include "dialogs/certificatetrustdialog.h"

#include "test_connectiondialog_support.h"

///
/// \brief Tests the related behavior in an isolated Qt Test executable.
///
class TestConnectionDialogCertificates : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanup();
    void clientCertificateActionFollowsSelection();
    void clientCertificateSelectorFillsRow();
    void selectionFollowsEndpointKeyType();
    void manualIdentitySelection();
    void restoredEccProfileKeepsItsOwnIdentity();
    void certificateStatusRowsAlignBadgeToRight();
    void serverTrustStateFollowsTrustList();
    void trustIsRefusedForACertificateOutsideItsValidity();
    void trustDialogFitsDetails_data();
    void trustDialogFitsDetails();

private:
    QTemporaryDir _settingsDirectory;
};

void TestConnectionDialogCertificates::initTestCase()
{
    QVERIFY(_settingsDirectory.isValid());
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName(QStringLiteral("OpenUaExplorerTests"));
    QCoreApplication::setApplicationName(QStringLiteral("TestConnectionDialogCertificates"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                       _settingsDirectory.path());
}

void TestConnectionDialogCertificates::cleanup()
{
    while (QGuiApplication::overrideCursor())
        QGuiApplication::restoreOverrideCursor();
    SettingsStore settings;
    settings.clear();
}


void TestConnectionDialogCertificates::clientCertificateActionFollowsSelection()
{
    ConnectionDialog dialog;
    auto *certificateMode = dialog.findChild<QComboBox *>(
        QStringLiteral("clientCertificateComboBox"));
    auto *certificateAction = dialog.findChild<QPushButton *>(
        QStringLiteral("clientCertificateViewButton"));
    auto *certificateEdit = dialog.findChild<QLineEdit *>(QStringLiteral("certificateEdit"));
    auto *privateKeyEdit = dialog.findChild<QLineEdit *>(QStringLiteral("privateKeyEdit"));
    auto *certificateWidget = dialog.findChild<CertificateSummaryWidget *>(
        QStringLiteral("clientCertificateWidget"));
    QVERIFY(certificateMode);
    QVERIFY(certificateAction);
    QVERIFY(certificateEdit);
    QVERIFY(privateKeyEdit);
    QVERIFY(certificateWidget);

    certificateMode->setCurrentIndex(0);
    QCOMPARE(certificateAction->text(), QStringLiteral("Generate..."));

    QCOMPARE(certificateMode->count(), 4);
    certificateMode->setCurrentIndex(3);
    QCOMPARE(certificateAction->text(), QStringLiteral("Import..."));

    PkiManager pki;
    QString preflightCertificateFile;
    QString preflightPrivateKeyFile;
    QString preflightError;
    if (!pki.generateClientCertificate(
            PkiManager::clientCertificateCommonName(),
            PkiManager::applicationUri(),
            &preflightCertificateFile, &preflightPrivateKeyFile, &preflightError)) {
        QSKIP(qPrintable(preflightError));
    }
    QVERIFY(QFile::remove(preflightCertificateFile));
    QVERIFY(QFile::remove(preflightPrivateKeyFile));

    certificateMode->setCurrentIndex(0);
    QTest::mouseClick(certificateAction, Qt::LeftButton);
    const ConnectionProfile profile = dialog.profile();
    QVERIFY(QFile::exists(profile.clientCertificateFile));
    QVERIFY(QFile::exists(profile.privateKeyFile));
    QCOMPARE(certificateMode->currentIndex(), 0);
    QCOMPARE(certificateMode->itemText(0),
             QStringLiteral("RSA (%1)")
                 .arg(QFileInfo(profile.clientCertificateFile).fileName()));
    QVERIFY(certificateEdit->text().isEmpty());
    QVERIFY(privateKeyEdit->text().isEmpty());

    QFile generatedCertificate(profile.clientCertificateFile);
    QVERIFY(generatedCertificate.open(QIODevice::ReadOnly));
    const QList<QSslCertificate> chain =
        QSslCertificate::fromData(generatedCertificate.readAll(), QSsl::Der);
    generatedCertificate.close();
    QVERIFY(!chain.isEmpty());
    QCOMPARE(certificateWidget->certificate(), chain.constFirst().toDer());

    QVERIFY(QFile::remove(profile.clientCertificateFile));
    QVERIFY(QFile::remove(profile.privateKeyFile));
}

///
/// \brief Switching curves must never overwrite or send the previous endpoint's key.
///
void TestConnectionDialogCertificates::selectionFollowsEndpointKeyType()
{
    using Type = PkiManager::KeyType;
    PkiManager pki;
    QString error;
    QVERIFY(pki.removeClientCertificate(&error, Type::P256));
    QVERIFY(pki.removeClientCertificate(&error, Type::P384));
    QString rsa, rsaKey;
    QVERIFY(pki.generateClientCertificate(PkiManager::clientCertificateCommonName(),
                                           PkiManager::applicationUri(), &rsa, &rsaKey, &error));
    ConnectionDialog dialog;
    auto *endpoints = dialog.findChild<EndpointDiscoveryWidget *>();
    QVERIFY(endpoints);
    EndpointInfo legacy = makeDialogEndpoint(QStringLiteral("opc.tcp://localhost:4840"));
    legacy.securityModeValue = 3;
    legacy.securityPolicy = QStringLiteral("http://opcfoundation.org/UA/SecurityPolicy#Basic256Sha256");
    EndpointInfo p256 = legacy;
    p256.securityPolicy = QStringLiteral("http://opcfoundation.org/UA/SecurityPolicy#ECC_nistP256_AesGcm");
    EndpointInfo p384 = legacy;
    p384.securityPolicy = QStringLiteral("http://opcfoundation.org/UA/SecurityPolicy#ECC_nistP384");
    endpoints->setEndpoints({legacy, p256, p384});
    QVERIFY(endpoints->selectEndpoint(p256.securityPolicy, 3));
    QVERIFY(dialog.profile().clientCertificateFile.isEmpty());
    QVERIFY(QMetaObject::invokeMethod(&dialog, "generateClientCertificate"));
    const auto first = dialog.profile();
    QVERIFY(PkiManager::validateClientCertificate(first.clientCertificateFile, first.privateKeyFile,
                                                  Type::P256));
    QVERIFY(endpoints->selectEndpoint(legacy.securityPolicy, 3));
    QCOMPARE(dialog.profile().clientCertificateFile, rsa);
    QCOMPARE(dialog.profile().privateKeyFile, rsaKey);
    QVERIFY(endpoints->selectEndpoint(p256.securityPolicy, 3));
    QCOMPARE(dialog.profile().clientCertificateFile, first.clientCertificateFile);
    QVERIFY(endpoints->selectEndpoint(p384.securityPolicy, 3));
    QVERIFY(dialog.profile().privateKeyFile.isEmpty());
    QVERIFY(QMetaObject::invokeMethod(&dialog, "validateAndAccept"));
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    QVERIFY(PkiManager::validateClientCertificate(dialog.profile().clientCertificateFile,
                                                  dialog.profile().privateKeyFile, Type::P384));
    QVERIFY(PkiManager::validateClientCertificate(rsa, rsaKey, Type::Rsa));
}

///
/// \brief Manual selection controls generation but cannot override the endpoint's key requirements.
///
void TestConnectionDialogCertificates::manualIdentitySelection()
{
    using Type = PkiManager::KeyType;
    ConnectionDialog dialog;
    auto *combo = dialog.findChild<QComboBox *>(QStringLiteral("clientCertificateComboBox"));
    auto *endpoints = dialog.findChild<EndpointDiscoveryWidget *>();
    QVERIFY(combo && endpoints);
    for (auto type : {Type::P256, Type::P384}) {
        combo->setCurrentIndex(combo->findData(int(type)));
        QVERIFY(combo->currentText().startsWith(QStringLiteral("EC P-")));
        QVERIFY(QMetaObject::invokeMethod(&dialog, "handleClientCertificateAction"));
        const auto profile = dialog.profile();
        QVERIFY(PkiManager::validateClientCertificate(profile.clientCertificateFile,
                                                      profile.privateKeyFile, type));
    }
    EndpointInfo endpoint = makeDialogEndpoint(QStringLiteral("opc.tcp://localhost:4840"));
    endpoint.securityModeValue = 3;
    endpoint.securityPolicy = QStringLiteral("http://opcfoundation.org/UA/SecurityPolicy#ECC_nistP256");
    endpoints->setEndpoints({endpoint});
    QCOMPARE(combo->currentData().toInt(), int(Type::P256));
    const auto expected = dialog.profile();
    combo->setCurrentIndex(combo->findData(int(Type::P384)));
    QVERIFY(dialog.profile().clientCertificateFile != expected.clientCertificateFile);
    answerNextQuestion(DialogButtonBox::Ok);
    QVERIFY(QMetaObject::invokeMethod(&dialog, "validateAndAccept"));
    QCOMPARE(dialog.result(), int(QDialog::Rejected));
    combo->setCurrentIndex(combo->findData(int(Type::P256)));
    QCOMPARE(dialog.profile().clientCertificateFile, expected.clientCertificateFile);
    QVERIFY(QMetaObject::invokeMethod(&dialog, "validateAndAccept"));
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
}

///
/// \brief Preserves an explicit certificate when discovery initially selects a different policy.
///
void TestConnectionDialogCertificates::restoredEccProfileKeepsItsOwnIdentity()
{
    DialogFakeBackend backend;
    ConnectionDialog dialog;
    dialog.setBackend(&backend);
    ConnectionProfile saved;
    saved.endpointUrl = QStringLiteral("opc.tcp://localhost:4840");
    saved.securityPolicy = QStringLiteral("http://opcfoundation.org/UA/SecurityPolicy#ECC_nistP384");
    saved.securityMode = 3;
    saved.clientCertificateFile = QStringLiteral("custom.der");
    saved.privateKeyFile = QStringLiteral("custom.pem");
    dialog.setProfile(saved);
    QVERIFY(QMetaObject::invokeMethod(&dialog, "discoverEndpoints"));
    EndpointInfo ecc = makeDialogEndpoint(saved.endpointUrl);
    ecc.securityPolicy = saved.securityPolicy;
    ecc.securityModeValue = 3;
    EndpointInfo rsa = ecc;
    rsa.securityPolicy = QStringLiteral("http://opcfoundation.org/UA/SecurityPolicy#Aes256_Sha256_RsaPss");
    emit backend.endpointsDiscovered({rsa, ecc}, {});
    QCOMPARE(dialog.profile().securityPolicy, saved.securityPolicy);
    QCOMPARE(dialog.profile().clientCertificateFile, saved.clientCertificateFile);
    QCOMPARE(dialog.profile().privateKeyFile, saved.privateKeyFile);
}

void TestConnectionDialogCertificates::clientCertificateSelectorFillsRow()
{
    ConnectionDialog dialog;
    auto *layout = dialog.findChild<QHBoxLayout *>(QStringLiteral("clientCertificateLayout"));
    auto *certificateMode = dialog.findChild<QComboBox *>(
        QStringLiteral("clientCertificateComboBox"));
    auto *certificateAction = dialog.findChild<QPushButton *>(
        QStringLiteral("clientCertificateViewButton"));
    QVERIFY(layout);
    QVERIFY(certificateMode);
    QVERIFY(certificateAction);

    QCOMPARE(layout->count(), 3);
    QCOMPARE(layout->stretch(1), 1);
    QCOMPARE(layout->itemAt(1)->widget(), certificateMode);
    QCOMPARE(layout->itemAt(2)->widget(), certificateAction);
}

void TestConnectionDialogCertificates::certificateStatusRowsAlignBadgeToRight()
{
    ConnectionDialog dialog;

    verifyRightAlignedCertificateStatus(dialog, QStringLiteral("clientCertificateWidget"));
    verifyRightAlignedCertificateStatus(dialog, QStringLiteral("serverCertificateWidget"));
}

void TestConnectionDialogCertificates::serverTrustStateFollowsTrustList()
{
    const QByteArray certificate = generateCertificate();
    if (certificate.isEmpty())
        QSKIP("Certificate generation is unavailable.");

    DialogFakeBackend backend;
    ConnectionDialog dialog;
    dialog.setBackend(&backend);

    auto *trustSection = dialog.findChild<QWidget *>(QStringLiteral("serverTrustSection"));
    auto *trustStatus = dialog.findChild<QLabel *>(QStringLiteral("serverTrustStatusLabel"));
    auto *trustButton = dialog.findChild<QPushButton *>(QStringLiteral("serverTrustButton"));
    QVERIFY(trustSection);
    QVERIFY(trustStatus);
    QVERIFY(trustButton);

    // Without an endpoint there is no certificate to reason about, so the section stays away.
    QVERIFY(!trustSection->isVisibleTo(&dialog));

    EndpointInfo endpoint = makeDialogEndpoint(QStringLiteral("opc.tcp://localhost:4840"));
    endpoint.securityMode = QStringLiteral("Sign & Encrypt");
    endpoint.securityModeValue = 3;
    endpoint.serverCertificate = certificate;
    emit backend.endpointsDiscovered({endpoint}, {});

    QVERIFY(trustSection->isVisibleTo(&dialog));
    QVERIFY(!isInTrustList(certificate));
    QCOMPARE(trustStatus->text(), QStringLiteral("Not in trust list"));
    QCOMPARE(trustButton->text(), QStringLiteral("Trust"));

    // Declining the confirmation leaves the trust list untouched.
    answerNextQuestion(DialogButtonBox::No);
    QTest::mouseClick(trustButton, Qt::LeftButton);
    QVERIFY(!isInTrustList(certificate));
    QCOMPARE(trustButton->text(), QStringLiteral("Trust"));

    answerNextQuestion(DialogButtonBox::Yes);
    QTest::mouseClick(trustButton, Qt::LeftButton);
    QVERIFY(isInTrustList(certificate));
    QCOMPARE(trustStatus->text(), QStringLiteral("In trust list"));
    QCOMPARE(trustButton->text(), QStringLiteral("Remove from trust list"));

    answerNextQuestion(DialogButtonBox::No);
    QTest::mouseClick(trustButton, Qt::LeftButton);
    QVERIFY(isInTrustList(certificate));
    QCOMPARE(trustButton->text(), QStringLiteral("Remove from trust list"));

    answerNextQuestion(DialogButtonBox::Yes);
    QTest::mouseClick(trustButton, Qt::LeftButton);
    QVERIFY(!isInTrustList(certificate));
    QCOMPARE(trustStatus->text(), QStringLiteral("Not in trust list"));
    QCOMPARE(trustButton->text(), QStringLiteral("Trust"));
}

void TestConnectionDialogCertificates::trustIsRefusedForACertificateOutsideItsValidity()
{
    DialogFakeBackend backend;
    ConnectionDialog dialog;
    dialog.setBackend(&backend);

    auto *trustButton = dialog.findChild<QPushButton *>(QStringLiteral("serverTrustButton"));
    QVERIFY(trustButton);

    // A certificate that fails the validity check keeps failing it on every connection, so
    // trusting it would change nothing.
    EndpointInfo endpoint = makeDialogEndpoint(QStringLiteral("opc.tcp://localhost:4840"));
    endpoint.securityMode = QStringLiteral("Sign & Encrypt");
    endpoint.securityModeValue = 3;
    endpoint.serverCertificate = QByteArrayLiteral("not-a-certificate");
    emit backend.endpointsDiscovered({endpoint}, {});

    QCOMPARE(trustButton->text(), QStringLiteral("Trust"));
    QVERIFY(!trustButton->isEnabled());
    QVERIFY(!trustButton->toolTip().isEmpty());
}

///
/// \brief Covers both server certificate views and the fallback for limited screen space.
///
void TestConnectionDialogCertificates::trustDialogFitsDetails_data()
{
    QTest::addColumn<bool>("viewOnly");
    QTest::addColumn<bool>("needsScrolling");
    QTest::newRow("trust-prompt") << false << false;
    QTest::newRow("read-only") << true << false;
    QTest::newRow("oversized-details") << false << true;
}

///
/// \brief Verifies the certificate fields fit on opening whenever screen space permits.
///
void TestConnectionDialogCertificates::trustDialogFitsDetails()
{
    QFETCH(bool, viewOnly);
    QFETCH(bool, needsScrolling);
    CertificateTrustDialog dialog;
    dialog.setViewOnly(viewOnly);
    dialog.setCertificate(QByteArrayLiteral("invalid"),
                          QStringLiteral("Certificate validation failed. BadCertificateUntrusted"));

    auto *scroll = dialog.findChild<QScrollArea *>(QStringLiteral("detailsScrollArea"));
    QVERIFY(scroll);
    if (needsScrolling) {
        auto *technicalGroup = scroll->findChild<QWidget *>(QStringLiteral("technicalGroupBox"));
        QVERIFY(technicalGroup);
        technicalGroup->setMinimumHeight(dialog.screen()->availableGeometry().height());
    }

    dialog.resize(680, 420);
    dialog.show();

    if (needsScrolling)
        QTRY_VERIFY(scroll->verticalScrollBar()->maximum() > 0);
    else
        QTRY_COMPARE_WITH_TIMEOUT(scroll->verticalScrollBar()->maximum(), 0, 1000);
    QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);
    QVERIFY(dialog.frameGeometry().height() <= dialog.screen()->availableGeometry().height());
}

QTEST_MAIN(TestConnectionDialogCertificates)

#include "test_connectiondialog_certificates.moc"
