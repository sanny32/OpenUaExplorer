// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file test_dialogbuttonbar.cpp
/// \brief Tests the shared DialogButtonBar control across all application dialogs.
///

#include <QHBoxLayout>
#include <QImage>
#include <QLayout>
#include <QPalette>
#include <QPushButton>
#include <QTest>
#include <QWidget>

#include "application.h"
#include "dialogs/callmethoddialog.h"
#include "dialogs/certificatedetailsdialog.h"
#include "dialogs/certificatesdialog.h"
#include "dialogs/certificatetrustdialog.h"
#include "dialogs/connectioncredentialsdialog.h"
#include "dialogs/connectiondialog.h"
#include "dialogs/customintervaldialog.h"
#include "dialogs/dialogabout.h"
#include "dialogs/dialogopcuainfo.h"
#include "dialogs/editfavoritedialog.h"
#include "dialogs/endpointsettingsdialog.h"
#include "dialogs/findserversdialog.h"
#include "dialogs/imageviewdialog.h"
#include "dialogs/messageboxdialog.h"
#include "dialogs/namespaceinspectordialog.h"
#include "dialogs/newsubscriptiondialog.h"
#include "dialogs/nodemonitordialog.h"
#include "dialogs/nodesetexportdialog.h"
#include "dialogs/settingsdialog.h"
#include "dialogs/subscriptionsdialog.h"
#include "dialogs/textviewdialog.h"
#include "dialogs/trendsettingsdialog.h"
#include "dialogs/writevaluedialog.h"
#include "opcua/qtopcuabackend.h"
#include "style/fusionstyle.h"
#include "widgets/coloredpushbutton.h"
#include "widgets/dialogbuttonbar.h"
#include "widgets/dialogbuttonbox.h"

#include <type_traits>

static_assert(std::is_base_of_v<AppBaseDialog, CallMethodDialog>);
static_assert(std::is_base_of_v<AppBaseDialog, CertificateDetailsDialog>);
static_assert(std::is_base_of_v<AppBaseDialog, CertificatesDialog>);
static_assert(std::is_base_of_v<AppBaseDialog, CertificateTrustDialog>);
static_assert(std::is_base_of_v<AppBaseDialog, ConnectionCredentialsDialog>);
static_assert(std::is_base_of_v<AppBaseDialog, ConnectionDialog>);
static_assert(std::is_base_of_v<AppBaseDialog, CustomIntervalDialog>);
static_assert(std::is_base_of_v<AppBaseDialog, DialogAbout>);
static_assert(std::is_base_of_v<AppBaseDialog, DialogOpcUaInfo>);
static_assert(std::is_base_of_v<AppBaseDialog, EditFavoriteDialog>);
static_assert(std::is_base_of_v<AppBaseDialog, EndpointSettingsDialog>);
static_assert(std::is_base_of_v<AppBaseDialog, FindServersDialog>);
static_assert(std::is_base_of_v<AppBaseDialog, ImageViewDialog>);
static_assert(std::is_base_of_v<AppBaseDialog, MessageBoxDialog>);
static_assert(std::is_base_of_v<AppBaseDialog, NamespaceInspectorDialog>);
static_assert(std::is_base_of_v<AppBaseDialog, NewSubscriptionDialog>);
static_assert(std::is_base_of_v<AppBaseDialog, NodeMonitorDialog>);
static_assert(std::is_base_of_v<AppBaseDialog, NodeSetExportDialog>);
static_assert(std::is_base_of_v<AppBaseDialog, SettingsDialog>);
static_assert(std::is_base_of_v<AppBaseDialog, SubscriptionsDialog>);
static_assert(std::is_base_of_v<AppBaseDialog, TextViewDialog>);
static_assert(std::is_base_of_v<AppBaseDialog, TrendSettingsDialog>);
static_assert(std::is_base_of_v<AppBaseDialog, WriteValueDialog>);

namespace {

///
/// \brief Converts a palette colour to 8-bit RGB matching QImage::pixelColor().
/// \param color Colour that may use a non-RGB spec (e.g. HSV from QColor::darker()).
/// \return Equivalent 8-bit RGB colour.
///
QColor renderedRgb(const QColor &color)
{
    return QColor::fromRgba(color.rgba64().toArgb32());
}

///
/// \brief Verifies a dialog's content area and full-width bottom button bar geometry and colours.
/// \param dialog Dialog under test.
/// \param expectPrimary True when the bar must have one accented default button.
///
void verifyDialogButtonBar(AppBaseDialog &dialog, bool expectPrimary = true)
{
    const char *className = dialog.metaObject()->className();
    auto *content = dialog.findChild<QWidget *>(
        QStringLiteral("contentArea"), Qt::FindDirectChildrenOnly);
    auto *bar = dialog.findChild<DialogButtonBar *>(
        QStringLiteral("buttonBar"), Qt::FindDirectChildrenOnly);
    QVERIFY2(content && bar, className);
    const QList<QPushButton *> buttons = bar->findChildren<QPushButton *>();
    QVERIFY2(!buttons.isEmpty(), className);
    QVERIFY2(bar->layout() != nullptr, className);
    QCOMPARE(bar->layout()->contentsMargins(), DialogButtonBar::defaultMargins);
    QCOMPARE(bar->layout()->spacing(), DialogButtonBar::defaultSpacing);

    QList<QPushButton *> defaultButtons;
    QList<ColoredPushButton *> coloredButtons;
    for (QPushButton *button : buttons) {
        if (button->isDefault())
            defaultButtons.append(button);
        if (auto *colored = qobject_cast<ColoredPushButton *>(button); colored && colored->isColored())
            coloredButtons.append(colored);
    }
    if (expectPrimary) {
        QCOMPARE(defaultButtons.size(), 1);
        QCOMPARE(coloredButtons.size(), 1);
        QCOMPARE(defaultButtons.first(), static_cast<QPushButton *>(coloredButtons.first()));
    } else {
        QVERIFY(defaultButtons.isEmpty());
        QVERIFY(coloredButtons.isEmpty());
    }

    dialog.show();
    QCoreApplication::processEvents();
    dialog.layout()->activate();

    QVERIFY2(!bar->isAncestorOf(dialog.focusWidget()), className);
    QCOMPARE(bar->width(), dialog.width());
    QCOMPARE(bar->geometry().bottom(), dialog.rect().bottom());
    QCOMPARE(content->geometry().bottom() + 1, bar->y());

    const QImage contentImg = content->grab().toImage();
    const QImage barImg = bar->grab().toImage();
    const QColor windowBg = renderedRgb(content->palette().color(QPalette::Window));
    QCOMPARE(contentImg.pixelColor(2, 2), windowBg);
    QVERIFY(bar->backgroundColor() != windowBg);
    QCOMPARE(barImg.pixelColor(2, 0), renderedRgb(bar->palette().color(QPalette::Mid)));
    QCOMPARE(barImg.pixelColor(2, 6), bar->backgroundColor());

    dialog.hide();
}

} // namespace

///
/// \brief Verifies DialogButtonBar layout defaults, top divider painting, and dialog wiring.
///
class TestDialogButtonBar : public QObject
{
    Q_OBJECT

private slots:
    void barLayoutDefaultsAndDividerPainting();
    void allDialogsUseSharedButtonBar();
    void buttonBarFollowsPaletteChanges();
};

///
/// \brief Verifies standalone bar defaults, Designer-style layout attachment, and top divider.
///
void TestDialogButtonBar::barLayoutDefaultsAndDividerPainting()
{
    DialogButtonBar codeBar;
    QCOMPARE(codeBar.sizePolicy().verticalPolicy(), QSizePolicy::Fixed);

    QHBoxLayout *layout = codeBar.contentLayout();
    QVERIFY(layout);
    QCOMPARE(layout->contentsMargins(), DialogButtonBar::defaultMargins);
    QCOMPARE(layout->spacing(), DialogButtonBar::defaultSpacing);

    DialogButtonBar designerBar;
    auto *installed = new QHBoxLayout(&designerBar);
    designerBar.ensurePolished();
    QCOMPARE(installed->contentsMargins(), DialogButtonBar::defaultMargins);
    QCOMPARE(installed->spacing(), DialogButtonBar::defaultSpacing);

    QPalette palette = designerBar.palette();
    palette.setColor(QPalette::Window, QColor(0xf1f3f6));
    palette.setColor(QPalette::Mid, QColor(0xd0d0d0));
    designerBar.setPalette(palette);
    designerBar.resize(240, 48);

    const QImage rendered = designerBar.grab().toImage();
    QCOMPARE(rendered.pixelColor(10, 0), QColor(0xd0d0d0));
    QVERIFY(designerBar.backgroundColor() != QColor(0xf1f3f6));
    QCOMPARE(rendered.pixelColor(10, 10), designerBar.backgroundColor());
}

///
/// \brief Verifies every application dialog mounts its actions in a full-width DialogButtonBar.
///
void TestDialogButtonBar::allDialogsUseSharedButtonBar()
{
    QtOpcUaBackend backend;

    CallMethodDialog callMethod(&backend);
    CertificateDetailsDialog certDetails;
    CertificatesDialog certificates;
    CertificateTrustDialog certTrust;
    ConnectionCredentialsDialog credentials;
    ConnectionDialog connection;
    CustomIntervalDialog customInterval;
    DialogAbout about;
    DialogOpcUaInfo opcUaInfo;
    EditFavoriteDialog editFavorite;
    EndpointSettingsDialog endpointSettings;
    FindServersDialog findServers;
    ImageViewDialog imageView;
    MessageBoxDialog messageBox;
    messageBox.setStandardButtons(DialogButtonBox::Ok);
    NamespaceInspectorCache namespaceCache;
    NamespaceInspectorDialog namespaceInspector(&backend, &namespaceCache);
    NewSubscriptionDialog newSubscription({});
    NodeMonitorDialog nodeMonitor(&backend);
    NodeSetExportDialog nodeSetExport(&backend, QStringLiteral("i=85"),
                                      QStringLiteral("Objects"), nullptr);
    SettingsDialog settings;
    SubscriptionsDialog subscriptions;
    TextViewDialog textView;
    TrendSettingsDialog trendSettings;
    WriteValueDialog writeValue;

    const QList<AppBaseDialog *> dialogs = {
        &callMethod, &certDetails, &certificates, &certTrust, &credentials,
        &connection, &customInterval, &about, &opcUaInfo, &editFavorite,
        &endpointSettings, &findServers, &imageView, &messageBox, &namespaceInspector,
        &newSubscription, &nodeMonitor, &nodeSetExport, &settings, &subscriptions,
        &textView, &trendSettings, &writeValue
    };

    for (AppBaseDialog *dialog : dialogs)
        verifyDialogButtonBar(*dialog, dialog != &certTrust);

    certTrust.setViewOnly(true);
    verifyDialogButtonBar(certTrust, true);

    DialogAbout enterDialog;
    enterDialog.show();
    QCoreApplication::processEvents();
    QTest::keyClick(&enterDialog, Qt::Key_Return);
    QCOMPARE(enterDialog.result(), int(QDialog::Accepted));
}

///
/// \brief Verifies content area and button bar track light and dark palette transitions.
///
void TestDialogButtonBar::buttonBarFollowsPaletteChanges()
{
    SettingsDialog dialog;
    auto *content = dialog.findChild<QWidget *>(
        QStringLiteral("contentArea"), Qt::FindDirectChildrenOnly);
    auto *bar = dialog.findChild<DialogButtonBar *>(
        QStringLiteral("buttonBar"), Qt::FindDirectChildrenOnly);
    QVERIFY(content && bar);

    dialog.show();
    QCoreApplication::processEvents();

    const QList<std::tuple<QColor, QColor, QColor>> themes = {
        { QColor(0xffffff), QColor(0xf1f3f6), QColor(0xd0d0d0) },
        { QColor(0x1c1c1e), QColor(0x2c2c2e), QColor(0x48484a) },
    };
    for (const auto &[base, window, border] : themes) {
        QPalette palette = dialog.palette();
        palette.setColor(QPalette::Base, base);
        palette.setColor(QPalette::Window, window);
        palette.setColor(QPalette::Mid, border);
        dialog.setPalette(palette);
        QCoreApplication::processEvents();

        QCOMPARE(content->grab().toImage().pixelColor(2, 2), window);
        const QImage barImg = bar->grab().toImage();
        QVERIFY(bar->backgroundColor() != window);
        QCOMPARE(barImg.pixelColor(2, 0), border);
        QCOMPARE(barImg.pixelColor(2, 6), bar->backgroundColor());
    }

    dialog.hide();

    for (bool dark : { false, true }) {
        dialog.setPalette(FusionStyle::palette(dark));
        verifyDialogButtonBar(dialog);
    }
}

int main(int argc, char *argv[])
{
    Application app(argc, argv);
    TestDialogButtonBar test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_dialogbuttonbar.moc"
