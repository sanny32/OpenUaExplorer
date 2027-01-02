// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file test_certificatesdialog.cpp
/// \brief UI tests for the PKI certificate management dialog.
///

#include <QAbstractItemModel>
#include <QAbstractScrollArea>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QScrollBar>
#include <QStyle>
#include <QTableView>
#include <QTest>

#include "dialogs/certificatesdialog.h"
#include "opcua/pkimanager.h"
#include "widgets/dialogbuttonbox.h"
#include "widgets/tableview.h"
#include "widgets/themedtoolbutton.h"

///
/// \brief Drives the certificates dialog through its client and trust-store flows.
///
class TestCertificatesDialog : public QObject
{
    Q_OBJECT

private slots:
    void showsClientCertificate();
    void switchingIdentitiesKeepsDialogWidth();
    void removalTargetsSelectedKeyType();
    void rejectsTrustedCertificateOnAccept();
    void trustStoreTableKeepsLongCellsScrollable();
};

namespace {

/// \brief Generates a client certificate and returns its DER bytes, skipping on failure.
/// \param commonName Subject common name for the generated certificate.
QByteArray generateCertificate(const QString &commonName = PkiManager::clientCertificateCommonName())
{
    PkiManager pki;
    QString certificateFile;
    QString privateKeyFile;
    QString error;
    if (!pki.generateClientCertificate(commonName,
                                       PkiManager::applicationUri(),
                                       &certificateFile, &privateKeyFile, &error)) {
        return {};
    }
    QFile file(certificateFile);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

///
/// \brief Verifies the client-certificate card reflects a present, valid identity.
///
void TestCertificatesDialog::showsClientCertificate()
{
    if (generateCertificate().isEmpty())
        QSKIP("Certificate generation is unavailable.");

    CertificatesDialog dialog;
    auto *fileValue = dialog.findChild<QLabel *>(QStringLiteral("certificateFileValue"));
    auto *statusValue = dialog.findChild<QLabel *>(QStringLiteral("statusValue"));
    auto *importButton = dialog.findChild<QPushButton *>(QStringLiteral("importClientButton"));
    auto *removeButton = dialog.findChild<QPushButton *>(QStringLiteral("removeClientButton"));
    auto *viewCertificateButton = dialog.findChild<ThemedToolButton *>(QStringLiteral("viewCertificateButton"));
    auto *viewKeyButton = dialog.findChild<ThemedToolButton *>(QStringLiteral("viewKeyButton"));
    QVERIFY(fileValue);
    QVERIFY(statusValue);
    QVERIFY(importButton);
    QVERIFY(removeButton);
    QVERIFY(viewCertificateButton);
    QVERIFY(viewKeyButton);

    QVERIFY(fileValue->text().endsWith(QStringLiteral(".der")));
    QCOMPARE(statusValue->text(), QStringLiteral("Valid"));
    QVERIFY(!importButton->isEnabled());
    QVERIFY(removeButton->isEnabled());
    QVERIFY(viewCertificateButton->linkStyle());
    QVERIFY(viewKeyButton->linkStyle());
    QVERIFY(viewCertificateButton->styleSheet().isEmpty());
    QVERIFY(viewKeyButton->styleSheet().isEmpty());
    QCOMPARE(viewCertificateButton->cursor().shape(), Qt::PointingHandCursor);
    QCOMPARE(viewKeyButton->cursor().shape(), Qt::PointingHandCursor);
    QVERIFY(viewCertificateButton->sizeHint().height() < importButton->sizeHint().height());
    QVERIFY(viewKeyButton->sizeHint().height() < importButton->sizeHint().height());
}

///
/// \brief Loading a certificate into an initially empty panel must not widen the dialog.
///
void TestCertificatesDialog::switchingIdentitiesKeepsDialogWidth()
{
    using Type = PkiManager::KeyType;
    PkiManager pki;
    QVERIFY(pki.removeClientCertificate(nullptr, Type::P384));
    for (auto type : {Type::Rsa, Type::P256}) {
        QVERIFY(pki.generateClientCertificate(PkiManager::clientCertificateCommonName(),
                                              PkiManager::applicationUri(), nullptr, nullptr,
                                              nullptr, type));
    }

    CertificatesDialog dialog;
    auto *types = dialog.findChild<QComboBox *>(QStringLiteral("keyTypeComboBox"));
    auto *thumbprint = dialog.findChild<QLabel *>(QStringLiteral("thumbprintValue"));
    QVERIFY(types && thumbprint);
    types->setCurrentIndex(types->findData(int(Type::P384)));
    dialog.show();
    QCoreApplication::processEvents();
    QVERIFY(thumbprint->text().isEmpty());
    const int width = dialog.width();
    for (auto type : {Type::P256, Type::Rsa, Type::P384}) {
        types->setCurrentIndex(types->findData(int(type)));
        QCoreApplication::processEvents();
        QCOMPARE(dialog.width(), width);
        QCOMPARE(thumbprint->text().isEmpty(), type == Type::P384);
        QVERIFY(thumbprint->fontMetrics().horizontalAdvance(thumbprint->text())
                <= thumbprint->contentsRect().width());
    }
}

///
/// \brief Applying a pending removal affects only the selected algorithm.
///
void TestCertificatesDialog::removalTargetsSelectedKeyType()
{
    QVERIFY(!generateCertificate().isEmpty());
    PkiManager pki;
    QString cert, key;
    QVERIFY(pki.generateClientCertificate(PkiManager::clientCertificateCommonName(),
                                           PkiManager::applicationUri(), &cert, &key, nullptr,
                                           PkiManager::KeyType::P384));
    CertificatesDialog dialog;
    auto *types = dialog.findChild<QComboBox *>(QStringLiteral("keyTypeComboBox"));
    auto *file = dialog.findChild<QLabel *>(QStringLiteral("certificateFileValue"));
    QVERIFY(types && file);
    QCOMPARE(types->count(), 3);
    types->setCurrentIndex(types->findData(int(PkiManager::KeyType::P384)));
    QVERIFY(file->text().endsWith(QStringLiteral("-nistP384.der")));
    QVERIFY(QMetaObject::invokeMethod(&dialog, "removeClientCertificate"));
    QVERIFY(!types->isEnabled());
    QVERIFY(QFile::exists(cert));
    QVERIFY(QMetaObject::invokeMethod(&dialog, "accept"));
    QVERIFY(!QFile::exists(cert));
    QVERIFY(!QFile::exists(key));
    QVERIFY(pki.clientCertificatePaths(nullptr, nullptr));
}

///
/// \brief Rejecting a trusted certificate and confirming moves it to the rejected store.
///
void TestCertificatesDialog::rejectsTrustedCertificateOnAccept()
{
    const QByteArray der = generateCertificate();
    if (der.isEmpty())
        QSKIP("Certificate generation is unavailable.");

    PkiManager pki;
    const QString fingerprint = PkiManager::fingerprint(der);
    QString error;
    QVERIFY(pki.setCertificateCategory(der, PkiManager::Category::Trusted, &error));

    CertificatesDialog dialog;
    auto *table = dialog.findChild<QTableView *>(QStringLiteral("tableView"));
    auto *rejectButton = dialog.findChild<QPushButton *>(QStringLiteral("rejectButton"));
    auto *buttonBox = dialog.findChild<DialogButtonBox *>(QStringLiteral("buttonBox"));
    QVERIFY(table);
    QVERIFY(rejectButton);
    QVERIFY(buttonBox);
    QPushButton *okButton = buttonBox->button(QDialogButtonBox::Ok);
    QVERIFY(okButton);

    QAbstractItemModel *model = table->model();
    int targetRow = -1;
    for (int row = 0; row < model->rowCount(); ++row) {
        const QByteArray rowDer = model->index(row, 0).data(Qt::UserRole).toByteArray();
        if (PkiManager::fingerprint(rowDer) == fingerprint) {
            targetRow = row;
            break;
        }
    }
    QVERIFY(targetRow >= 0);

    table->selectRow(targetRow);
    QVERIFY(rejectButton->isEnabled());
    rejectButton->click();
    QVERIFY(okButton->isEnabled());
    okButton->click();

    const auto contains = [&fingerprint](const QList<QByteArray> &certificates) {
        for (const QByteArray &certificate : certificates)
            if (PkiManager::fingerprint(certificate) == fingerprint)
                return true;
        return false;
    };
    QVERIFY(!contains(pki.certificates(PkiManager::Category::Trusted)));
    QVERIFY(contains(pki.certificates(PkiManager::Category::Rejected)));

    pki.removeCertificate(der);
}

///
/// \brief Long trust-store fields keep their full column width behind a horizontal scrollbar.
///
void TestCertificatesDialog::trustStoreTableKeepsLongCellsScrollable()
{
    const QString commonName(64, QLatin1Char('W'));
    const QByteArray der = generateCertificate(commonName);
    if (der.isEmpty())
        QSKIP("Certificate generation is unavailable.");

    PkiManager pki;
    QString error;
    QVERIFY(pki.setCertificateCategory(der, PkiManager::Category::Trusted, &error));

    CertificatesDialog dialog;
    auto *table = dialog.findChild<TableView *>(QStringLiteral("tableView"));
    QVERIFY(table);
    QVERIFY(table->fullTextHorizontalScroll());

    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));

    QCOMPARE(table->sizeAdjustPolicy(), QAbstractScrollArea::AdjustIgnored);
    QCOMPARE(table->textElideMode(), Qt::ElideNone);
    QCOMPARE(table->horizontalScrollBarPolicy(), Qt::ScrollBarAsNeeded);
    QCOMPARE(table->horizontalHeader()->sectionResizeMode(0), QHeaderView::Interactive);
    QCOMPARE(table->horizontalHeader()->sectionResizeMode(1), QHeaderView::Interactive);

    const int textWidth = table->fontMetrics().horizontalAdvance(commonName);
    const int textMargin = table->style()->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, table) + 1;
    const int minimumFullTextWidth = textWidth + textMargin * 2 + 16;
    QVERIFY(table->columnWidth(0) >= minimumFullTextWidth);
    QVERIFY(table->columnWidth(1) >= minimumFullTextWidth);
    QVERIFY(table->horizontalHeader()->length() > table->viewport()->width());
    QVERIFY(table->horizontalScrollBar()->maximum() > 0);

    pki.removeCertificate(der);
}

QTEST_MAIN(TestCertificatesDialog)

#include "test_certificatesdialog.moc"
