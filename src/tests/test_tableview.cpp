// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file test_tableview.cpp
/// \brief Tests the shared TableView widget.
///

#include <QFontMetrics>
#include <QHeaderView>
#include <QStandardItemModel>
#include <QTest>

#include "widgets/headerview.h"
#include "widgets/tableview.h"

///
/// \brief UI tests for TableView.
///
class TestTableView : public QObject
{
    Q_OBJECT

private slots:
    void horizontalHeaderDefaultsToSingleLineHeight();
    void resizeToContentsFitsBoldHeaderWithoutWrapping();
    void headerShrinksBackToSingleLineWhenColumnsWiden();
};

///
/// \brief The shared table header starts at one-line height.
///
void TestTableView::horizontalHeaderDefaultsToSingleLineHeight()
{
    TableView view;
    auto *header = view.headerView();
    QVERIFY(header);

    view.resize(800, 200);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));

    const QFontMetrics fm(header->font());
    QVERIFY(header->height() < fm.lineSpacing() * 2 + 14);
}

///
/// \brief ResizeToContents sizes sections for the bold header label so empty tables stay one line.
///
void TestTableView::resizeToContentsFitsBoldHeaderWithoutWrapping()
{
    QStandardItemModel model(0, 3);
    model.setHorizontalHeaderLabels(
        {QStringLiteral("Security Policy"), QStringLiteral("Security Mode"), QStringLiteral("Status")});

    TableView view;
    view.setModel(&model);
    auto *header = view.headerView();
    QVERIFY(header);
    header->setSectionResizeMode(0, QHeaderView::Stretch);
    header->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(2, QHeaderView::ResizeToContents);

    view.resize(520, 200);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    QCoreApplication::processEvents();

    const QFontMetrics fm(header->font());
    QVERIFY(header->height() < fm.lineSpacing() * 2 + 14);
}

///
/// \brief Widening a previously wrapped column restores the header to one-line height.
///
void TestTableView::headerShrinksBackToSingleLineWhenColumnsWiden()
{
    QStandardItemModel model(0, 2);
    model.setHorizontalHeaderLabels(
        {QStringLiteral("Data Type"), QStringLiteral("Actual Interval")});

    TableView view;
    view.setModel(&model);
    auto *header = view.headerView();
    QVERIFY(header);

    view.resize(400, 200);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));

    header->resizeSection(0, 200);
    header->resizeSection(1, 200);
    QCoreApplication::processEvents();
    const int singleLineHeight = header->height();

    header->resizeSection(1, 70);
    QCoreApplication::processEvents();
    QVERIFY(header->height() > singleLineHeight);

    header->resizeSection(1, 200);
    QCoreApplication::processEvents();
    QCOMPARE(header->height(), singleLineHeight);
}

QTEST_MAIN(TestTableView)

#include "test_tableview.moc"
