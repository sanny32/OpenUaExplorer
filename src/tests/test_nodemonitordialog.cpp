// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file test_nodemonitordialog.cpp
/// \brief Tests timestamp display in the live signal monitor.
///

#include <QLabel>
#include <QPushButton>
#include <QTest>
#include <QTimeZone>
#include <QtCharts/QCategoryAxis>
#include <QtCharts/QChartView>

#include "application.h"
#include "dialogs/nodemonitordialog.h"
#include "test_connectioncontroller_support.h"

class TestNodeMonitorDialog : public QObject
{
    Q_OBJECT

private slots:
    void changingModeReformatsThePausedSample();
    void liveWindowIncludesSamplesAheadOfClientClock();
};

///
/// \brief Checks that changing the display zone preserves the paused sample and viewport.
///
void TestNodeMonitorDialog::changingModeReformatsThePausedSample()
{
    theApp()->setTimestampMode(AppSettings::TimestampMode::Utc);
    FakeOpcUaBackend backend;
    NodeMonitorDialog monitor(&backend);
    auto *source = monitor.findChild<QLabel *>(QStringLiteral("sourceTimeLabel"));
    auto *server = monitor.findChild<QLabel *>(QStringLiteral("serverTimeLabel"));
    auto *pause = monitor.findChild<QPushButton *>(QStringLiteral("pauseButton"));
    auto *view = monitor.findChild<QChartView *>();
    QVERIFY(source);
    QVERIFY(server);
    QVERIFY(pause);
    QVERIFY(view);
    const auto axes = view->chart()->axes(Qt::Horizontal);
    QCOMPARE(axes.size(), 1);
    auto *axis = qobject_cast<QCategoryAxis *>(axes.constFirst());
    QVERIFY(axis);

    OpcUaNodeInfo node;
    node.nodeId = QStringLiteral("ns=2;s=Signal");
    node.nodeClass = OpcUa::Variable;
    monitor.setTarget(node);

    OpcUaDataValue sample;
    sample.nodeId = node.nodeId;
    sample.value = 42.0;
    sample.sourceTimestamp = QDateTime(QDate(2025, 1, 15), QTime(9, 0), QTimeZone::UTC);
    sample.serverTimestamp = sample.sourceTimestamp.addSecs(1);
    emit backend.dataValuesReady({sample}, {});
    QCOMPARE(source->text(), QStringLiteral("2025-01-15 09:00:00.000Z"));
    QCOMPARE(server->text(), QStringLiteral("2025-01-15 09:00:01.000Z"));

    pause->setChecked(true);
    const qreal start = axis->min();
    const qreal end = axis->max();
    const auto utcLabels = axis->categoriesLabels();
    QCOMPARE(utcLabels.size(), 4);
    QCOMPARE(utcLabels.first(), QDateTime::fromMSecsSinceEpoch(qint64(start), QTimeZone::UTC)
                                    .toString(QStringLiteral("HH:mm:ss")));
    auto buffered = sample;
    buffered.sourceTimestamp = sample.sourceTimestamp.addSecs(20);
    emit backend.dataValuesReady({buffered}, {});

    theApp()->setTimestampMode(AppSettings::TimestampMode::LocalTime);
    const QString timeFormat = QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz");
    QVERIFY(source->text().startsWith(sample.sourceTimestamp.toLocalTime().toString(timeFormat)));
    QVERIFY(server->text().startsWith(sample.serverTimestamp.toLocalTime().toString(timeFormat)));
    QCOMPARE(axis->min(), start);
    QCOMPARE(axis->max(), end);
    QCOMPARE(axis->categoriesLabels().first(), QDateTime::fromMSecsSinceEpoch(qint64(start))
                                                   .toString(QStringLiteral("HH:mm:ss")));

    theApp()->setTimestampMode(AppSettings::TimestampMode::Utc);
    QCOMPARE(source->text(), QStringLiteral("2025-01-15 09:00:00.000Z"));
    QCOMPARE(axis->categoriesLabels(), utcLabels);
}

///
/// \brief Checks that resuming the monitor reveals a buffered sample ahead of the client clock.
///
void TestNodeMonitorDialog::liveWindowIncludesSamplesAheadOfClientClock()
{
    FakeOpcUaBackend backend;
    NodeMonitorDialog monitor(&backend);
    OpcUaNodeInfo node;
    node.nodeId = QStringLiteral("ns=2;s=Signal");
    node.nodeClass = OpcUa::Variable;
    monitor.setTarget(node);

    auto *view = monitor.findChild<QChartView *>();
    auto *pause = monitor.findChild<QPushButton *>(QStringLiteral("pauseButton"));
    QVERIFY(view);
    QVERIFY(pause);
    const auto axes = view->chart()->axes(Qt::Horizontal);
    QCOMPARE(axes.size(), 1);
    auto *axis = qobject_cast<QCategoryAxis *>(axes.constFirst());
    QVERIFY(axis);
    pause->setChecked(true);
    const qreal end = axis->max();

    OpcUaDataValue sample;
    sample.nodeId = node.nodeId;
    sample.value = 42.0;
    sample.serverTimestamp = QDateTime::currentDateTimeUtc().addSecs(3 * 3600);
    emit backend.dataValuesReady({sample}, {});
    QCOMPARE(axis->max(), end);

    pause->setChecked(false);
    QVERIFY(axis->max() >= qreal(sample.serverTimestamp.toMSecsSinceEpoch()));
    QCOMPARE(axis->max() - axis->min(), qreal(60000));
    const qreal resumedEnd = axis->max();
    monitor.show();
    QTRY_VERIFY(axis->max() > resumedEnd);
}

int main(int argc, char **argv)
{
    Application app(argc, argv);
    TestNodeMonitorDialog test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_nodemonitordialog.moc"
