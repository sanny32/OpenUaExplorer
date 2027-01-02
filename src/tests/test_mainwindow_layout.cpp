// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

#include <QAction>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMenu>
#include <QScrollArea>
#include <QScreen>
#include <QSettings>
#include <QSplitter>
#include <QTemporaryDir>
#include <QTest>
#include <QWidget>

#include "application.h"
#include "appsettings.h"
#include "mainwindow.h"
#include "settingsstore.h"
#include "widgets/dataview.h"
#include "widgets/favoriteswidget.h"
#include "widgets/maintoolbar.h"
#include "widgets/maintoolbutton.h"
#include "widgets/trendpanelwidget.h"

namespace {

///
/// \brief Builds a splitter state that collapses the trend section, as saved by
///        builds that still allowed collapsing.
/// \return Serialized state for the vertical central splitter.
///
QByteArray collapsedSplitterState()
{
    QSplitter splitter(Qt::Vertical);
    splitter.addWidget(new QWidget(&splitter));
    splitter.addWidget(new QWidget(&splitter));
    splitter.setChildrenCollapsible(true);
    splitter.setSizes({500, 0});
    return splitter.saveState();
}

}

class TestMainWindowLayout : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanup();

    void toolbarDefaultMatchesDisplay();
    void compactToolbarTogglesAndPersists();
    void favoritesSpacingFollowsCompactView();
    void centralSplitterSectionsAreNotCollapsible();
    void restoredStateKeepsSectionsUncollapsible();
    void restoredZeroHeightTrendPanelStaysVisible();
    void viewMenuEntryHidesAndShowsTrendPanel();
    void hiddenTrendPanelIsRestoredHidden();
    void hidingTheTrendPanelIsPersistedOnClose();
    void viewMenuEntriesTrackTheDataViewTabs();
    void closedDataViewTabIsRestoredClosed();
    void closingEveryTabCollapsesTheDataViewSection();

private:
    QSplitter *centralSplitter(MainWindow &window) const;
    TrendPanelWidget *trendPanel(MainWindow &window) const;
    QAction *trendPanelAction(MainWindow &window) const;
    DataView *dataView(MainWindow &window) const;
    QAction *eventsPageAction(MainWindow &window) const;

    QTemporaryDir _settingsDirectory;
};

void TestMainWindowLayout::initTestCase()
{
    QVERIFY(_settingsDirectory.isValid());
    QCoreApplication::setOrganizationName(QStringLiteral("OpenUaExplorerLayoutTests"));
    QCoreApplication::setApplicationName(QStringLiteral("OpenUaExplorerLayoutTests"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                       _settingsDirectory.path());
}

void TestMainWindowLayout::cleanup()
{
    SettingsStore settings;
    settings.clear();
}

QSplitter *TestMainWindowLayout::centralSplitter(MainWindow &window) const
{
    return window.findChild<QSplitter *>(QStringLiteral("centralSplitter"));
}

TrendPanelWidget *TestMainWindowLayout::trendPanel(MainWindow &window) const
{
    return window.findChild<TrendPanelWidget *>(QStringLiteral("trendPanelWidget"));
}

QAction *TestMainWindowLayout::trendPanelAction(MainWindow &window) const
{
    return window.findChild<QAction *>(QStringLiteral("actionViewTrendPanel"));
}

DataView *TestMainWindowLayout::dataView(MainWindow &window) const
{
    return window.findChild<DataView *>(QStringLiteral("dataView"));
}

QAction *TestMainWindowLayout::eventsPageAction(MainWindow &window) const
{
    return window.findChild<QAction *>(QStringLiteral("actionViewEvents"));
}

///
/// \brief Checks the platform default with an empty settings store.
///
void TestMainWindowLayout::toolbarDefaultMatchesDisplay()
{
    MainWindow window;
    auto *action = window.findChild<QAction *>("actionCompactToolbar");
    QVERIFY(action);
#ifdef Q_OS_MACOS
    QVERIFY(action->isChecked());
#else
    QCOMPARE(action->isChecked(), window.screen()->availableGeometry().height() < 900);
#endif
}

///
/// \brief Checks both button layouts and persistence independently of dock restoration.
///
void TestMainWindowLayout::compactToolbarTogglesAndPersists()
{
    AppSettings().setRestoreLayoutOnStartup(false);
    AppSettings().setCompactToolbar(false);
    {
        MainWindow window;
        auto *menu = window.findChild<QMenu *>("menuView");
        auto *action = window.findChild<QAction *>("actionCompactToolbar");
        auto *toolbar = window.findChild<MainToolBar *>();
        QVERIFY(menu && action && toolbar);
        QVERIFY(menu->actions().contains(action));
        QCOMPARE(action->text(), MainWindow::tr("Compact View"));
        QVERIFY(action->isCheckable());
        QVERIFY(!action->isChecked());
        window.show();
        QCoreApplication::processEvents();
        const int fullHeight = toolbar->height();
        const auto buttons = toolbar->findChildren<MainToolButton *>();
        QVERIFY(!buttons.isEmpty());
        QVERIFY(toolbar->favoritesButton());
        action->trigger();
        QTRY_VERIFY(toolbar->height() < fullHeight);
        QEvent languageChange(QEvent::LanguageChange);
        QCoreApplication::sendEvent(toolbar, &languageChange);
        int iconOnlyCount = 0;
        for (auto *button : buttons) {
            const QAction *buttonAction = button->defaultAction();
            const bool iconOnly = buttonAction
                && (buttonAction->objectName() == QLatin1String("actionSettings")
                    || buttonAction->objectName() == QLatin1String("actionTheme"));
            if (iconOnly)
                ++iconOnlyCount;
            QCOMPARE(button->toolButtonStyle(),
                     iconOnly ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
            QCOMPARE(button->iconSize(), QSize(20, 20));
            QVERIFY(!button->text().isEmpty());
            QVERIFY(button->isVisible());
            QVERIFY(button->width() >= button->sizeHint().width());
            QVERIFY(!button->icon().isNull());
            QVERIFY(!button->toolTip().isEmpty());
        }
        QVERIFY(iconOnlyCount >= 1);
        action->trigger();
        QTRY_COMPARE(toolbar->height(), fullHeight);
        for (auto *button : buttons) {
            QCOMPARE(button->toolButtonStyle(), Qt::ToolButtonTextUnderIcon);
            QCOMPARE(button->iconSize(), QSize(24, 24));
            QVERIFY(button->minimumWidth() >= MainToolButton::minWidth);
        }
        action->trigger();
    }
    MainWindow restored;
    auto *action = restored.findChild<QAction *>("actionCompactToolbar");
    QVERIFY(action);
    QVERIFY(action->isChecked());
    auto *toolbar = restored.findChild<MainToolBar *>();
    QVERIFY(toolbar);
    QCOMPARE(toolbar->toolButtonStyle(), Qt::ToolButtonTextBesideIcon);
}

///
/// \brief Checks that reopening Favorites updates both empty and populated layouts.
///
void TestMainWindowLayout::favoritesSpacingFollowsCompactView()
{
    AppSettings().setCompactToolbar(false);
    MainWindow window;
    window.show();
    auto *toolbar = window.findChild<MainToolBar *>();
    auto *action = window.findChild<QAction *>("actionCompactToolbar");
    auto *popup = window.findChild<FavoritesWidget *>();
    QVERIFY(toolbar && action && popup);
    auto *search = popup->findChild<QLineEdit *>("searchEdit");
    auto *searchLayout = popup->findChild<QLayout *>("searchLayout");
    auto *empty = popup->findChild<QLabel *>("emptyLabel");
    auto *list = popup->findChild<QScrollArea *>("scrollArea");
    QVERIFY(search && searchLayout && empty && list);

    toolbar->favoritesButton()->click();
    QVERIFY(popup->isVisible());
    popup->setFavorites({});
    const int fullHeight = popup->height();
    const int searchHeight = search->sizeHint().height();
    const int searchSpacing = searchLayout->spacing();
    const int margin = empty->margin();
    const QMargins outer = popup->layout()->contentsMargins();
    const QList<ConnectionProfile> profiles{ConnectionProfile(), ConnectionProfile()};
    popup->setFavorites(profiles);
    const int listHeight = list->height();
    popup->hide();

    action->trigger();
    toolbar->favoritesButton()->click();
    popup->setFavorites({});
    QVERIFY(popup->height() < fullHeight);
    QVERIFY(empty->margin() < margin);
    QVERIFY(popup->layout()->contentsMargins().left() < outer.left());
    QCOMPARE(search->sizeHint().height(), searchHeight);
    QCOMPARE(searchLayout->spacing(), searchSpacing);
    popup->setFavorites(profiles);
    QVERIFY(list->height() < listHeight);
    popup->hide();

    action->trigger();
    toolbar->favoritesButton()->click();
    popup->setFavorites({});
    QCOMPARE(popup->height(), fullHeight);
    QCOMPARE(popup->layout()->contentsMargins(), outer);
    popup->setFavorites(profiles);
    QCOMPARE(list->height(), listHeight);
}

void TestMainWindowLayout::centralSplitterSectionsAreNotCollapsible()
{
    MainWindow window;

    QSplitter *splitter = centralSplitter(window);
    QVERIFY(splitter);
    QVERIFY(!splitter->childrenCollapsible());
}

void TestMainWindowLayout::restoredStateKeepsSectionsUncollapsible()
{
    AppSettings settings;
    settings.setRestoreLayoutOnStartup(true);
    settings.setCentralSplitterState(collapsedSplitterState());

    MainWindow window;

    QSplitter *splitter = centralSplitter(window);
    QVERIFY(splitter);
    QVERIFY(!splitter->childrenCollapsible());
}

void TestMainWindowLayout::restoredZeroHeightTrendPanelStaysVisible()
{
    AppSettings settings;
    settings.setRestoreLayoutOnStartup(true);
    settings.setCentralSplitterState(collapsedSplitterState());

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    TrendPanelWidget *panel = trendPanel(window);
    QVERIFY(panel);
    QVERIFY(panel->height() > 0);

    const QList<int> sizes = centralSplitter(window)->sizes();
    QCOMPARE(sizes.size(), 2);
    QVERIFY(sizes.at(1) > 0);
}

void TestMainWindowLayout::viewMenuEntryHidesAndShowsTrendPanel()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QAction *action = trendPanelAction(window);
    TrendPanelWidget *panel = trendPanel(window);
    QVERIFY(action);
    QVERIFY(panel);
    QVERIFY(action->isChecked());
    QVERIFY(panel->isVisible());

    action->trigger();
    QVERIFY(panel->isHidden());

    action->trigger();
    QVERIFY(panel->isVisible());
}

void TestMainWindowLayout::hiddenTrendPanelIsRestoredHidden()
{
    AppSettings settings;
    settings.setRestoreLayoutOnStartup(true);
    settings.setTrendPanelVisible(false);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QVERIFY(trendPanel(window)->isHidden());
    QVERIFY(!trendPanelAction(window)->isChecked());

    // The hidden panel reports a zero section size, which must not be mistaken for
    // a section dragged away.
    const QList<int> sizes = centralSplitter(window)->sizes();
    QCOMPARE(sizes.size(), 2);
    QVERIFY(sizes.at(0) > 0);
    QCOMPARE(sizes.at(1), 0);
}

void TestMainWindowLayout::hidingTheTrendPanelIsPersistedOnClose()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    trendPanelAction(window)->trigger();
    QVERIFY(window.close());

    QVERIFY(!AppSettings().trendPanelVisible());
}

void TestMainWindowLayout::viewMenuEntriesTrackTheDataViewTabs()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    DataView *view = dataView(window);
    QAction *action = eventsPageAction(window);
    QVERIFY(view);
    QVERIFY(action);
    QVERIFY(action->isCheckable());
    QVERIFY(action->isChecked());

    action->trigger();
    QVERIFY(!view->isPageVisible(DataView::EventsPage));

    action->trigger();
    QVERIFY(view->isPageVisible(DataView::EventsPage));
    QCOMPARE(view->currentPage(), static_cast<int>(DataView::EventsPage));

    // Closing the tab itself unchecks the entry instead of reopening the page.
    view->setPageVisible(DataView::EventsPage, false);
    QVERIFY(!action->isChecked());
    QVERIFY(!view->isPageVisible(DataView::EventsPage));
}

void TestMainWindowLayout::closedDataViewTabIsRestoredClosed()
{
    {
        MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        eventsPageAction(window)->trigger();
        QVERIFY(window.close());
    }

    AppSettings settings;
    settings.setRestoreLayoutOnStartup(true);
    QCOMPARE(settings.closedDataAccessPages(), QList<int>{int(DataView::EventsPage)});

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QVERIFY(!dataView(window)->isPageVisible(DataView::EventsPage));
    QVERIFY(!eventsPageAction(window)->isChecked());
}

void TestMainWindowLayout::closingEveryTabCollapsesTheDataViewSection()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    DataView *view = dataView(window);
    TrendPanelWidget *panel = trendPanel(window);
    QVERIFY(view);
    QVERIFY(panel);
    QVERIFY(view->isVisible());

    view->setClosedPages({int(DataView::DataAccessPage), int(DataView::EventsPage),
                          int(DataView::DataHistoryPage), int(DataView::EventsHistoryPage)});
    QTest::qWait(50);

    QVERIFY(!view->hasVisiblePages());
    QVERIFY(view->isHidden());
    QVERIFY(panel->height() > 0);

    eventsPageAction(window)->trigger();
    QTest::qWait(50);

    QVERIFY(view->isVisible());
    QVERIFY(view->height() > 0);
    QVERIFY(panel->height() > 0);
}

int main(int argc, char *argv[])
{
    Application app(argc, argv);
    TestMainWindowLayout test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_mainwindow_layout.moc"
