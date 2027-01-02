// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file test_appstyle.cpp
/// \brief Tests how the application style paints item-view cells.
///

#include <QBrush>
#include <QColor>
#include <QCoreApplication>
#include <QFrame>
#include <QHeaderView>
#include <QImage>
#include <QItemSelectionModel>
#include <QMenu>
#include <QPainter>
#include <QPalette>
#include <QSet>
#include <QStandardItemModel>
#include <QStyleFactory>
#include <QStyleOptionDockWidget>
#include <QStyleOptionFocusRect>
#include <QStyleOptionMenuItem>
#include <QTableView>
#include <QTabBar>
#include <QTabWidget>
#include <QTest>
#include <QTreeView>
#include <QWidget>

#include "application.h"
#include "macpalette.h"
#include "style/appstyle.h"
#include "style/macappstyle.h"
#include "style/macthemefactory.h"
#include "style/qlementineappstyle.h"
#include "widgets/elidedlabel.h"
#include "widgets/themedtoolbutton.h"
#include "widgets/tableview.h"
#include "widgets/treeview.h"

///
/// \brief Tests for QlementineAppStyle's item painting.
///
class TestAppStyle : public QObject
{
    Q_OBJECT

private slots:
    void darkToolbarSeparators();
    void darkMenuSeparatorMatchesToolbar();
    void headerSeparators_data();
    void headerSeparators();
    void dockWidgetTitleUsesBoldTextAndDistinctBackground_data();
    void dockWidgetTitleUsesBoldTextAndDistinctBackground();
    void dockWidgetSeparatorUsesSplitterColors_data();
    void dockWidgetSeparatorUsesSplitterColors();
    void styledPanelFramePaintsCardBackdrop_data();
    void styledPanelFramePaintsCardBackdrop();
    void selectedTabHasNoBottomShadowSeam_data();
    void selectedTabHasNoBottomShadowSeam();
    void menuItemWithNoRecolorKeepsIconColor_data();
    void menuItemWithNoRecolorKeepsIconColor();
    void macSplitButtonSharesOneBezel();
    void mutedLabelSurvivesPolish();
    void centeredCellsKeepTheModelForeground();
    void autoRaiseToolButtonsHaveNoMacBezel();
    void macWindowBackgroundUsesNeutralChrome();
    void stripedViewsKeepTheSystemSelectionColor();
    void unstripedViewsUseTheSystemSelectionColor();
    void nativeUnstripedViewsIgnoreTheSystemSelectionColor();
    void hoverUsesTheNativeFillOverModelBackground();
    void hoverFillsTheBranchStripLikeTheRestOfTheRow();
    void itemViewFocusFrameIsHidden();
    void focusedSelectionHasNoCellFrame();
};

namespace {

/// \brief Unmistakable stand-in for the OS accent, so the check does not depend on it.
const QColor loudHighlight(0xff, 0x00, 0xff);
const QColor loudModelBackground(0xff, 0x00, 0x00);

///
/// \brief Renders a two-row tree with its first row selected.
/// \param viaAppStyle Whether the proxy style paints, or the bare Windows 11 style.
/// \param striped Whether the view uses alternating row colours.
/// \param focused Whether the selected item owns keyboard focus.
/// \return Rendered viewport.
///
QImage renderSelection(bool viaAppStyle, bool striped, bool focused = false)
{
    QStandardItemModel model(2, 1);
    model.setItem(0, 0, new QStandardItem(QStringLiteral("First")));
    model.setItem(1, 0, new QStandardItem(QStringLiteral("Second")));

    // Naming the base style keeps the case under test off the platform's default one.
    const QScopedPointer<QStyle> style(
        viaAppStyle ? static_cast<QStyle *>(new AppStyle(QStringLiteral("windows11")))
                    : QStyleFactory::create(QStringLiteral("windows11")));
    if (style.isNull())
        return {};

    QTreeView view;
    view.setStyle(style.data());
    view.setAllColumnsShowFocus(true);
    QPalette palette = view.palette();
    palette.setColor(QPalette::Highlight, loudHighlight);
    view.setPalette(palette);
    view.setAlternatingRowColors(striped);
    view.setModel(&model);
    view.setHeaderHidden(true);
    view.resize(160, 60);
    view.show();
    if (!QTest::qWaitForWindowExposed(&view))
        return {};
    const QModelIndex selected = model.index(0, 0);
    view.setCurrentIndex(selected);
    view.selectionModel()->select(selected, QItemSelectionModel::Select);
    if (focused)
        view.setFocus(Qt::OtherFocusReason);
    else
        view.clearFocus();
    QCoreApplication::processEvents();

    const QImage rendered = view.viewport()->grab().toImage();
    view.hide();
    // The style outlives the view only if the view stops using it first.
    view.setStyle(nullptr);
    return rendered;
}

///
/// \brief Renders a two-row tree while the first row is hovered.
/// \param modelBackground Optional background supplied by the model for the hovered item.
/// \return Rendered viewport.
///
QImage renderHover(const QColor &modelBackground)
{
    QStandardItemModel model(2, 1);
    auto *first = new QStandardItem(QStringLiteral("First"));
    if (modelBackground.isValid())
        first->setBackground(modelBackground);
    model.setItem(0, 0, first);
    model.setItem(1, 0, new QStandardItem(QStringLiteral("Second")));

    AppStyle style(QStringLiteral("windows11"));
    QTreeView view;
    view.setStyle(&style);
    view.setAlternatingRowColors(true);
    QPalette palette = view.palette();
    palette.setColor(QPalette::Highlight, loudHighlight);
    view.setPalette(palette);
    view.setModel(&model);
    view.setHeaderHidden(true);
    view.resize(160, 60);
    view.show();
    if (!QTest::qWaitForWindowExposed(&view))
        return {};

    QTest::mouseMove(view.viewport(), view.visualRect(model.index(0, 0)).center());
    QCoreApplication::processEvents();
    const QImage rendered = view.viewport()->grab().toImage();
    view.hide();
    view.setStyle(nullptr);
    return rendered;
}

///
/// \brief Renders an item-view focus primitive through the proxy or bare Fusion style.
/// \param viaAppStyle Whether AppStyle or the bare style paints the primitive.
/// \return Rendered focus rectangle canvas.
///
QImage renderItemViewFocus(bool viaAppStyle)
{
    const QScopedPointer<QStyle> style(
        viaAppStyle ? static_cast<QStyle *>(new AppStyle(QStringLiteral("fusion")))
                    : QStyleFactory::create(QStringLiteral("fusion")));
    if (style.isNull())
        return {};

    QTreeView view;
    view.setStyle(style.data());
    QImage image(80, 28, QImage::Format_ARGB32_Premultiplied);
    image.fill(loudModelBackground);

    QStyleOptionFocusRect option;
    option.initFrom(&view);
    option.rect = image.rect().adjusted(2, 2, -2, -2);
    option.state |= QStyle::State_HasFocus | QStyle::State_KeyboardFocusChange;

    QPainter painter(&image);
    style->drawPrimitive(QStyle::PE_FrameFocusRect, &option, &painter, &view);
    painter.end();
    view.setStyle(nullptr);
    return image;
}

///
/// \brief Reports whether a rendering contains at least one pixel of an exact colour.
/// \param image Rendered viewport.
/// \param color Colour to look for.
/// \return True when the colour occurs.
///
bool containsColor(const QImage &image, const QColor &color)
{
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (image.pixelColor(x, y) == color)
                return true;
        }
    }
    return false;
}

///
/// \brief Reports whether the first row uses a colour across the viewport width.
/// \param image Rendered viewport.
/// \param color Expected row colour.
/// \return True when both edges of the first row use the colour.
///
bool firstRowUsesColor(const QImage &image, const QColor &color)
{
    const int y = qMin(7, image.height() - 1);
    return image.pixelColor(1, y) == color
        && image.pixelColor(image.width() - 2, y) == color;
}

///
/// \brief Colour samples taken from a tree while one of its rows is hovered.
///
struct HoveredRowSamples
{
    QColor branch; ///< Indentation strip that carries the disclosure chevron.
    QColor cell;   ///< Empty part of the hovered row, past its label.
    QColor quiet;  ///< Same part of the row that is not hovered.
};

///
/// \brief Renders a tree holding an expandable row and samples that row while it is hovered.
/// \param samples Receives the branch, cell, and unhovered colours.
/// \return True when the view was exposed and the samples were taken.
///
bool renderHoveredBranchRow(HoveredRowSamples *samples)
{
    QStandardItemModel model;
    auto *expandable = new QStandardItem(QStringLiteral("Parent"));
    expandable->appendRow(new QStandardItem(QStringLiteral("Child")));
    model.appendRow(expandable);
    model.appendRow(new QStandardItem(QStringLiteral("Plain")));

    AppStyle style(QStringLiteral("windows11"));
    TreeView view;
    view.setStyle(&style);
    view.setModel(&model);
    view.setHeaderHidden(true);
    view.setIndentation(40);
    view.resize(300, 80);
    view.show();
    if (!QTest::qWaitForWindowExposed(&view))
        return false;

    const QRect hoveredRow = view.visualRect(model.index(0, 0));
    const QRect quietRow = view.visualRect(model.index(1, 0));
    QTest::mouseMove(view.viewport(),
                     QPoint(view.viewport()->width() - 10, hoveredRow.center().y()));
    QCoreApplication::processEvents();

    const QImage rendered = view.viewport()->grab().toImage();
    view.hide();
    // The style outlives the view only if the view stops using it first.
    view.setStyle(nullptr);
    if (rendered.isNull())
        return false;

    samples->branch = rendered.pixelColor(2, hoveredRow.center().y());
    samples->cell = rendered.pixelColor(rendered.width() - 5, hoveredRow.center().y());
    samples->quiet = rendered.pixelColor(rendered.width() - 5, quietRow.center().y());
    return true;
}

///
/// \brief Counts pixels of an exact colour in a rendering.
/// \param image Rendered viewport.
/// \param color Colour to count.
/// \return Number of matching pixels.
///
int colorPixelCount(const QImage &image, const QColor &color)
{
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (image.pixelColor(x, y) == color)
                ++count;
        }
    }
    return count;
}

///
/// \brief Sums lightness contrast against a background over a region, measuring glyph ink weight.
/// \param image Rendered image.
/// \param region Region to sample.
/// \param background Background colour to measure contrast against.
/// \return Total lightness delta across the region.
///
qint64 textInkWeight(const QImage &image, const QRect &region, const QColor &background)
{
    qint64 total = 0;
    for (int y = region.top(); y <= region.bottom(); ++y) {
        for (int x = region.left(); x <= region.right(); ++x)
            total += qAbs(image.pixelColor(x, y).lightness() - background.lightness());
    }
    return total;
}

///
/// \brief Paints a horizontal dock-widget resize handle and returns its midpoint colour.
/// \param style Style rendering the primitive.
/// \param state Style state flags (normal or hovered).
/// \return Rendered pixel colour at the separator midpoint.
///
QColor paintDockSeparator(const QStyle &style, QStyle::State state)
{
    QStyleOption option;
    option.rect = QRect(0, 0, 40, 1);
    option.state = state;
    QImage image(option.rect.size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    style.drawPrimitive(QStyle::PE_IndicatorDockWidgetResizeHandle, &option, &painter);
    return image.pixelColor(20, 0);
}

} // namespace

#if defined(HAVE_QLEMENTINE_APP_STYLE)

namespace {

///
/// \brief Renders a single-cell table styled by the application style.
/// \param alignment Text alignment of the cell.
/// \param textColor Foreground the model contributes, or an invalid colour for none.
/// \return Rendered viewport.
///
QImage renderCell(Qt::Alignment alignment, const QColor &textColor)
{
    QStandardItemModel model(1, 1);
    auto *item = new QStandardItem(QStringLiteral("Good"));
    item->setTextAlignment(alignment);
    if (textColor.isValid())
        item->setForeground(QBrush(textColor));
    model.setItem(0, 0, item);

    QlementineAppStyle style;
    QTableView view;
    view.setStyle(&style);
    view.setModel(&model);
    view.horizontalHeader()->hide();
    view.verticalHeader()->hide();
    view.resize(160, 60);
    view.show();
    if (!QTest::qWaitForWindowExposed(&view))
        return {};

    const QImage rendered = view.viewport()->grab().toImage();
    view.hide();
    // The style outlives the view only if the view stops using it first.
    view.setStyle(nullptr);
    return rendered;
}

///
/// \brief Reports whether a rendering contains a clearly green pixel.
/// \param image Rendered viewport.
/// \return True when a pixel is dominated by its green channel.
///
/// Text is antialiased, so the drawn colour is matched by hue rather than exactly.
///
bool containsGreenText(const QImage &image)
{
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor pixel = image.pixelColor(x, y);
            if (pixel.green() > pixel.red() + 30 && pixel.green() > pixel.blue() + 30)
                return true;
        }
    }
    return false;
}

///
/// \brief Renders a tool button of the macOS style on a plain white backdrop.
/// \param autoRaise Whether the button is flat until hovered.
/// \return Rendered button.
///
QImage renderMacToolButton(bool autoRaise)
{
    MacAppStyle style;
    QWidget host;
    host.setAutoFillBackground(true);
    QPalette palette = host.palette();
    palette.setColor(QPalette::Window, Qt::white);
    host.setPalette(palette);
    host.resize(80, 60);

    ThemedToolButton button(&host);
    button.setStyle(&style);
    button.setAutoRaise(autoRaise);
    button.setGeometry(20, 15, 28, 24);

    host.show();
    if (!QTest::qWaitForWindowExposed(&host))
        return {};

    const QImage rendered = host.grab(button.geometry()).toImage();
    host.hide();
    // The style outlives the button only if the button stops using it first.
    button.setStyle(nullptr);
    return rendered;
}

///
/// \brief Counts the distinct colours of a rendering.
/// \param image Rendered widget.
/// \return Number of distinct pixel colours.
///
int distinctColorCount(const QImage &image)
{
    QSet<QRgb> colors;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x)
            colors.insert(image.pixel(x, y));
    }
    return colors.size();
}

} // namespace

///
/// \brief Centred columns honour a model's Qt::ForegroundRole like left-aligned ones do.
///
/// The style draws centred item text itself, which used to drop the colour the delegate
/// had put into the item palette, leaving greyed-out or status-coloured cells unstyled.
///
void TestAppStyle::centeredCellsKeepTheModelForeground()
{
    const QColor modelForeground(0, 150, 64);

    const QImage centered = renderCell(Qt::AlignCenter, modelForeground);
    QVERIFY(!centered.isNull());
    QVERIFY(containsGreenText(centered));

    const QImage leftAligned = renderCell(Qt::AlignLeft | Qt::AlignVCenter, modelForeground);
    QVERIFY(!leftAligned.isNull());
    QVERIFY(containsGreenText(leftAligned));

    // Without a model foreground the theme colour still decides.
    const QImage themed = renderCell(Qt::AlignCenter, QColor());
    QVERIFY(!themed.isNull());
    QVERIFY(!containsGreenText(themed));
}

///
/// \brief Flat tool buttons stay borderless under the macOS style.
///
/// The style bezels ThemedToolButtons so toolbar rows line up, which drew a frame around
/// the trend panel's collapse chevron as well.
///
void TestAppStyle::autoRaiseToolButtonsHaveNoMacBezel()
{
    const QImage bezeled = renderMacToolButton(false);
    QVERIFY(!bezeled.isNull());
    QVERIFY(distinctColorCount(bezeled) > 1);

    const QImage flat = renderMacToolButton(true);
    QVERIFY(!flat.isNull());
    QCOMPARE(distinctColorCount(flat), 1);
}

#else

void TestAppStyle::centeredCellsKeepTheModelForeground()
{
    QSKIP("Built without the Qlementine application style.");
}

void TestAppStyle::autoRaiseToolButtonsHaveNoMacBezel()
{
    QSKIP("Built without the Qlementine application style.");
}

#endif // HAVE_QLEMENTINE_APP_STYLE

///
/// \brief Disabled menu separators retain the toolbar line color and thickness.
///
void TestAppStyle::darkMenuSeparatorMatchesToolbar()
{
    AppStyle style(QStringLiteral("fusion"));
    QImage image(80, 32, QImage::Format_RGB32);
    const QColor background(30, 30, 30);
    image.fill(background);
    QPainter painter(&image);
    QStyleOption toolbar;
    toolbar.rect = QRect(0, 0, 80, 9);
    toolbar.palette.setColor(QPalette::Window, background);
    toolbar.palette.setColor(QPalette::WindowText, Qt::white);
    style.drawPrimitive(QStyle::PE_IndicatorToolBarSeparator, &toolbar, &painter, nullptr);

    QStyleOptionMenuItem item;
    item.menuItemType = QStyleOptionMenuItem::Separator;
    item.rect = QRect(0, 16, 80, 6);
    item.palette = toolbar.palette;
    item.palette.setColor(QPalette::Disabled, QPalette::WindowText, Qt::gray);
    item.palette.setCurrentColorGroup(QPalette::Disabled);
    style.drawControl(QStyle::CE_MenuItem, &item, &painter, nullptr);
    painter.end();

    const QPoint center = item.rect.center();
    QCOMPARE(image.pixelColor(center), image.pixelColor(toolbar.rect.center()));
    QCOMPARE(image.pixelColor(center + QPoint(30, 0)), image.pixelColor(center));
    QCOMPARE(image.pixelColor(center + QPoint(0, 1)), background);
}

///
/// \brief Dark toolbar separators remain visible with either toolbar orientation.
///
void TestAppStyle::darkToolbarSeparators()
{
    AppStyle style(QStringLiteral("fusion"));
    const QColor background(30, 30, 30);
    for (bool horizontal : {true, false}) {
        QImage image(horizontal ? QSize(9, 48) : QSize(48, 9), QImage::Format_RGB32);
        image.fill(background);
        QStyleOption option;
        option.rect = image.rect();
        option.state.setFlag(QStyle::State_Horizontal, horizontal);
        option.palette.setColor(QPalette::Window, background);
        option.palette.setColor(QPalette::WindowText, Qt::white);
        QPainter painter(&image);
        style.drawPrimitive(QStyle::PE_IndicatorToolBarSeparator, &option, &painter, nullptr);
        painter.end();

        const QPoint center = image.rect().center();
        const QPoint axis = horizontal ? QPoint(0, 1) : QPoint(1, 0);
        QVERIFY(image.pixelColor(center).lightness() > background.lightness() + 40);
        QCOMPARE(image.pixelColor(center + axis * 10), image.pixelColor(center));
        QCOMPARE(image.pixelColor(center + axis * 22), background);
        QCOMPARE(image.pixelColor(center + QPoint(axis.y(), axis.x())), background);
    }
}

///
/// \brief Exercises both Qlementine styles at standard and Retina pixel densities.
///
void TestAppStyle::headerSeparators_data()
{
    QTest::addColumn<bool>("mac");
    QTest::addColumn<int>("scale");
    QTest::newRow("mac") << true << 1;
    QTest::newRow("mac-retina") << true << 2;
    QTest::newRow("qlementine") << false << 1;
    QTest::newRow("qlementine-retina") << false << 2;
}

///
/// \brief Adjacent sections share one border even after hiding and moving columns.
///
void TestAppStyle::headerSeparators()
{
#if defined(HAVE_QLEMENTINE_APP_STYLE)
    QFETCH(bool, mac);
    QFETCH(int, scale);
    MacAppStyle macStyle;
    QlementineAppStyle regularStyle;
    QStandardItemModel model(1, 4);
    TableView table;
    table.setModel(&model);
    table.verticalHeader()->hide();
    auto *header = table.horizontalHeader();
    header->setStyle(mac ? &macStyle : &regularStyle);
    header->setDefaultSectionSize(80);
    table.resize(400, 120);
    table.show();
    QCoreApplication::processEvents();

    for (bool rearranged : {false, true}) {
        if (rearranged) {
            header->hideSection(0);
            header->moveSection(3, 1);
        }
        auto *viewport = header->viewport();
        QImage image(viewport->size() * scale, QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(scale);
        image.fill(Qt::transparent);
        viewport->render(&image);
        const int y = image.height() / 2;
        for (int section : {1, 2}) {
            const int x = header->sectionViewportPosition(section) * scale;
            QVERIFY(x >= 5 * scale && x + 3 * scale < image.width());
            const auto background = image.pixel(x - 5 * scale, y);
            int width = 0;
            for (int dx = -3 * scale; dx < 3 * scale; ++dx)
                width += image.pixel(x + dx, y) != background;
            QCOMPARE(width, scale);
        }
    }
#else
    QSKIP("Built without the Qlementine application style.");
#endif
}

///
/// \brief Exercises dock-title painting for both Qlementine-based styles.
///
void TestAppStyle::dockWidgetTitleUsesBoldTextAndDistinctBackground_data()
{
    QTest::addColumn<bool>("mac");
    QTest::newRow("mac") << true;
    QTest::newRow("qlementine") << false;
}

///
/// \brief Dock panel titles stand out from the window chrome with a darker fill and bold text.
///
void TestAppStyle::dockWidgetTitleUsesBoldTextAndDistinctBackground()
{
#if defined(HAVE_QLEMENTINE_APP_STYLE)
    QFETCH(bool, mac);
    MacAppStyle macStyle;
    QlementineAppStyle regularStyle;
    QlementineAppStyle &style = mac ? static_cast<QlementineAppStyle &>(macStyle) : regularStyle;

    QStyleOptionDockWidget option;
    option.rect = QRect(0, 0, 220, 24);
    option.title = QStringLiteral("Address Space");

    QFont baseFont;
    baseFont.setPointSize(13);
    baseFont.setBold(false);

    QImage actual(option.rect.size(), QImage::Format_ARGB32_Premultiplied);
    actual.fill(Qt::transparent);
    {
        QPainter painter(&actual);
        painter.setFont(baseFont);
        static_cast<const QStyle &>(style).drawControl(
            QStyle::CE_DockWidgetTitle, &option, &painter);
    }

    const QColor titleBg = actual.pixelColor(200, 12);
    const QColor windowBg = style.theme().palette.color(QPalette::Window);
    QVERIFY(titleBg != windowBg);
    if (mac) {
        const QRgb expected = theApp() && theApp()->theme().isDark()
            ? MacPalette::Dark::kDockTitle
            : MacPalette::Light::kDockTitle;
        QCOMPARE(titleBg, QColor(expected));
    } else {
        QCOMPARE(titleBg, style.theme().backgroundColorMain3);
    }

    const QRect textRect = option.rect.adjusted(6, 0, -42, 0);
    QImage regularText(option.rect.size(), QImage::Format_ARGB32_Premultiplied);
    regularText.fill(titleBg);
    {
        QPainter painter(&regularText);
        painter.setFont(baseFont);
        painter.setPen(style.theme().secondaryColor);
        painter.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine,
                         option.title);
    }

    const QRect sampleRect = textRect.adjusted(0, 0, 0, -1);
    QVERIFY(textInkWeight(actual, sampleRect, titleBg)
            > textInkWeight(regularText, sampleRect, titleBg));
#else
    QSKIP("Built without the Qlementine application style.");
#endif
}

///
/// \brief Exercises dock-separator painting for both Qlementine-based styles.
///
void TestAppStyle::dockWidgetSeparatorUsesSplitterColors_data()
{
    QTest::addColumn<bool>("mac");
    QTest::newRow("mac") << true;
    QTest::newRow("qlementine") << false;
}

///
/// \brief Dock resize handles paint visible border lines that intensify on hover.
///
void TestAppStyle::dockWidgetSeparatorUsesSplitterColors()
{
#if defined(HAVE_QLEMENTINE_APP_STYLE)
    QFETCH(bool, mac);
    MacAppStyle macStyle;
    QlementineAppStyle regularStyle;
    QlementineAppStyle &style = mac ? static_cast<QlementineAppStyle &>(macStyle) : regularStyle;

    const QColor normal = paintDockSeparator(style, QStyle::State_Enabled);
    const QColor hovered = paintDockSeparator(style, QStyle::State_Enabled | QStyle::State_MouseOver);
    QCOMPARE(normal, style.theme().borderColor);
    QCOMPARE(hovered, style.theme().borderColorHovered);
    QVERIFY(hovered != normal);
#else
    QSKIP("Built without the Qlementine application style.");
#endif
}

///
/// \brief Exercises StyledPanel QFrame rendering for both Qlementine-based styles.
///
void TestAppStyle::styledPanelFramePaintsCardBackdrop_data()
{
    QTest::addColumn<bool>("mac");
    QTest::newRow("mac") << true;
    QTest::newRow("qlementine") << false;
}

///
/// \brief Plain QFrame::StyledPanel cards paint a visible fill and border instead of staying blank.
///
void TestAppStyle::styledPanelFramePaintsCardBackdrop()
{
#if defined(HAVE_QLEMENTINE_APP_STYLE)
    QFETCH(bool, mac);
    MacAppStyle macStyle;
    QlementineAppStyle regularStyle;
    QlementineAppStyle &style = mac ? static_cast<QlementineAppStyle &>(macStyle) : regularStyle;

    QFrame frame;
    frame.setStyle(&style);
    frame.setFrameShape(QFrame::StyledPanel);
    frame.resize(160, 60);

    QImage image(frame.size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    frame.render(&image);

    QVERIFY(image.pixelColor(80, 30).alpha() > 0);
    QCOMPARE(image.pixelColor(80, 0), style.theme().borderColor);
    QVERIFY(image.pixelColor(80, 30) != style.theme().borderColor);
#else
    QSKIP("Built without the Qlementine application style.");
#endif
}

///
/// \brief Exercises selected-tab baseline rendering for both Qlementine-based styles.
///
void TestAppStyle::selectedTabHasNoBottomShadowSeam_data()
{
    QTest::addColumn<bool>("mac");
    QTest::newRow("mac") << true;
    QTest::newRow("qlementine") << false;
}

///
/// \brief Selected north tabs do not cast a drop shadow below their baseline into the tab pane.
///
void TestAppStyle::selectedTabHasNoBottomShadowSeam()
{
#if defined(HAVE_QLEMENTINE_APP_STYLE)
    QFETCH(bool, mac);
    MacAppStyle macStyle;
    QlementineAppStyle regularStyle;
    QlementineAppStyle &style = mac ? static_cast<QlementineAppStyle &>(macStyle) : regularStyle;

    QTabWidget tabs;
    tabs.setStyle(&style);
    tabs.tabBar()->setStyle(&style);
    tabs.addTab(new QWidget(), QStringLiteral("About"));
    tabs.addTab(new QWidget(), QStringLiteral("Authors"));
    tabs.tabBar()->setMinimumHeight(44);
    tabs.resize(320, 160);
    tabs.show();
    QVERIFY(QTest::qWaitForWindowExposed(&tabs));
    QCoreApplication::processEvents();

    QImage image(tabs.size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    tabs.render(&image);

    const QRect tabRect = tabs.tabBar()->tabRect(0);
    const int tabCenterX = tabs.tabBar()->pos().x() + tabRect.center().x();
    const int seamTopY = tabs.tabBar()->pos().y() + tabRect.bottom() + 1;
    const QColor paneColor = image.pixelColor(tabCenterX, seamTopY + 20);
    for (int dy = 0; dy < 6; ++dy)
        QCOMPARE(image.pixelColor(tabCenterX, seamTopY + dy), paneColor);

    tabs.hide();
    tabs.tabBar()->setStyle(nullptr);
    tabs.setStyle(nullptr);
#else
    QSKIP("Built without the Qlementine application style.");
#endif
}

///
/// \brief Exercises un-recoloured menu icons for both Qlementine-based styles.
///
void TestAppStyle::menuItemWithNoRecolorKeepsIconColor_data()
{
    QTest::addColumn<bool>("mac");
    QTest::newRow("mac") << true;
    QTest::newRow("qlementine") << false;
}

///
/// \brief Menu actions marked qlementineNoRecolor keep their original swatch colour.
///
void TestAppStyle::menuItemWithNoRecolorKeepsIconColor()
{
#if defined(HAVE_QLEMENTINE_APP_STYLE)
    QFETCH(bool, mac);
    MacAppStyle macStyle;
    QlementineAppStyle regularStyle;
    QlementineAppStyle &style = mac ? static_cast<QlementineAppStyle &>(macStyle) : regularStyle;

    const QColor swatch(0x00, 0xb4, 0x46);
    QPixmap pixmap(12, 12);
    pixmap.fill(swatch);

    QMenu menu;
    menu.setStyle(&style);
    QAction *action = menu.addAction(QIcon(pixmap), QStringLiteral("Remove FloatValue"));
    action->setProperty("qlementineNoRecolor", true);
    menu.ensurePolished();
    menu.resize(menu.sizeHint());

    QImage image(menu.size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    menu.render(&image);

    QVERIFY(containsColor(image, swatch));
    menu.setStyle(nullptr);
#else
    QSKIP("Built without the Qlementine application style.");
#endif
}

///
/// \brief The menu arrow shares both the fill and outer border of the main action.
///
void TestAppStyle::macSplitButtonSharesOneBezel()
{
#if defined(HAVE_QLEMENTINE_APP_STYLE)
    MacAppStyle style;
    ThemedToolButton button;
    QMenu menu;
    button.setStyle(&style);
    button.setMenu(&menu);
    button.setPopupMode(QToolButton::MenuButtonPopup);
    button.setIconSize(QSize(16, 16));
    button.resize(100, 30);

    for (bool enabled : {true, false}) {
        button.setEnabled(enabled);
        QImage image(button.size(), QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        button.render(&image, QPoint(), QRegion(), QWidget::DrawChildren);
        for (int y : {0, 3, 26, 29})
            QCOMPARE(image.pixel(89, y), image.pixel(40, y));
        QVERIFY(distinctColorCount(image.copy(83, 8, 13, 14)) > 1);
    }
#else
    QSKIP("Built without the Qlementine application style.");
#endif
}

///
/// \brief The application style must preserve secondary text when a hidden label is first shown.
///
void TestAppStyle::mutedLabelSurvivesPolish()
{
#if defined(HAVE_QLEMENTINE_APP_STYLE)
    MacAppStyle style;
    ElidedLabel label;
    label.setStyle(&style);
    label.setPalette(MacThemeFactory::makeDarkTheme().palette);
    label.setForegroundRole(QPalette::PlaceholderText);
    label.setText(QStringLiteral("Objects/Data/Conditions/CycleComplete"));
    label.show();
    const QImage muted = label.grab().toImage();
    QCOMPARE(label.foregroundRole(), QPalette::PlaceholderText);
    label.setForegroundRole(QPalette::WindowText);
    QVERIFY(label.grab().toImage() != muted);
#else
    QSKIP("Built without the Qlementine application style.");
#endif
}

///
/// \brief Keeps the macOS light window background on its neutral chrome shade.
///
void TestAppStyle::macWindowBackgroundUsesNeutralChrome()
{
#if defined(HAVE_QLEMENTINE_APP_STYLE)
    const auto light = MacThemeFactory::makeLightTheme();
    const auto dark = MacThemeFactory::makeDarkTheme();
    const QColor background(0xececec);
    QCOMPARE(light.backgroundColorMain2, background);
    QCOMPARE(light.backgroundColorTabBar, background);
    for (const auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        QCOMPARE(light.palette.color(group, QPalette::Window), background);
        QCOMPARE(light.palette.color(group, QPalette::Base), QColor(Qt::white));
        QCOMPARE(dark.palette.color(group, QPalette::Window), QColor(0x2c2c2e));
        QCOMPARE(dark.palette.color(group, QPalette::Base), QColor(0x1c1c1e));
    }
#else
    QSKIP("Built without the Qlementine application style.");
#endif
}

///
/// \brief Striped item views preserve the selection colour supplied by the system palette.
///
void TestAppStyle::stripedViewsKeepTheSystemSelectionColor()
{
    if (!QStyleFactory::keys().contains(QStringLiteral("windows11"), Qt::CaseInsensitive))
        QSKIP("Only the native Windows 11 style ties the selection fill to row stripes.");

    const QImage proxied = renderSelection(true, true);
    QVERIFY(!proxied.isNull());
    QVERIFY(containsColor(proxied, loudHighlight));

    const QImage bare = renderSelection(false, true);
    QVERIFY(!bare.isNull());
    QVERIFY(containsColor(bare, loudHighlight));
}

///
/// \brief Unstriped item views use the selection colour supplied by the system palette.
///
void TestAppStyle::unstripedViewsUseTheSystemSelectionColor()
{
    if (!QStyleFactory::keys().contains(QStringLiteral("windows11"), Qt::CaseInsensitive))
        QSKIP("Only the native Windows 11 style replaces unstriped selection colours.");

    const QImage proxied = renderSelection(true, false);
    const QImage bare = renderSelection(false, false);
    QVERIFY(!proxied.isNull());
    QVERIFY(!bare.isNull());
    QVERIFY(colorPixelCount(proxied, loudHighlight)
            > colorPixelCount(bare, loudHighlight));
}

///
/// \brief The native control demonstrates why unstriped views need the proxy override.
///
void TestAppStyle::nativeUnstripedViewsIgnoreTheSystemSelectionColor()
{
    if (!QStyleFactory::keys().contains(QStringLiteral("windows11"), Qt::CaseInsensitive))
        QSKIP("Only the native Windows 11 style replaces unstriped selection colours.");

    const QImage bare = renderSelection(false, false);
    QVERIFY(!bare.isNull());
    QVERIFY(!firstRowUsesColor(bare, loudHighlight));
}

///
/// \brief Hover uses the native neutral fill even when the model supplies a background.
///
void TestAppStyle::hoverUsesTheNativeFillOverModelBackground()
{
    if (!QStyleFactory::keys().contains(QStringLiteral("windows11"), Qt::CaseInsensitive))
        QSKIP("Only the native Windows 11 style supplies this hover fill.");

    const QImage plain = renderHover(QColor());
    const QImage modelColoured = renderHover(loudModelBackground);
    QVERIFY(!plain.isNull());
    QVERIFY(!modelColoured.isNull());
    QCOMPARE(modelColoured, plain);
    QVERIFY(!containsColor(modelColoured, loudHighlight));
}

///
/// \brief The hover fill covers a tree row evenly, chevron indentation included.
///
/// The tree paints the row background under every cell and then lets the delegate paint the
/// cell on top, so a translucent hover fill applied in both places lands twice everywhere
/// except in the branch strip, leaving a lighter box around the disclosure chevron.
///
void TestAppStyle::hoverFillsTheBranchStripLikeTheRestOfTheRow()
{
    if (!QStyleFactory::keys().contains(QStringLiteral("windows11"), Qt::CaseInsensitive))
        QSKIP("Only the native Windows 11 style supplies this hover fill.");

    HoveredRowSamples samples;
    QVERIFY(renderHoveredBranchRow(&samples));
    QVERIFY(samples.branch.isValid());
    QVERIFY(samples.cell != samples.quiet);
    QCOMPARE(samples.branch, samples.cell);
}

///
/// \brief Item views suppress the current-cell focus frame.
///
void TestAppStyle::itemViewFocusFrameIsHidden()
{
    const QImage proxied = renderItemViewFocus(true);
    const QImage bare = renderItemViewFocus(false);
    QVERIFY(!proxied.isNull());
    QVERIFY(!bare.isNull());

    const int pixelCount = proxied.width() * proxied.height();
    QCOMPARE(colorPixelCount(proxied, loudModelBackground), pixelCount);
    QVERIFY(colorPixelCount(bare, loudModelBackground) < pixelCount);
}

///
/// \brief Keyboard focus does not add a frame around the current selected cell.
///
void TestAppStyle::focusedSelectionHasNoCellFrame()
{
    if (!QStyleFactory::keys().contains(QStringLiteral("windows11"), Qt::CaseInsensitive))
        QSKIP("Only the native Windows 11 style draws this cell frame.");

    const QImage focused = renderSelection(true, true, true);
    const QImage unfocused = renderSelection(true, true, false);
    QVERIFY(!focused.isNull());
    QVERIFY(!unfocused.isNull());
    QCOMPARE(focused, unfocused);

    const QImage nativeFocused = renderSelection(false, true, true);
    const QImage nativeUnfocused = renderSelection(false, true, false);
    QVERIFY(!nativeFocused.isNull());
    QVERIFY(!nativeUnfocused.isNull());
    QVERIFY(nativeFocused != nativeUnfocused);
}
int main(int argc, char *argv[])
{
    // The style reads the application theme in its constructor.
    Application app(argc, argv);
    TestAppStyle test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_appstyle.moc"
