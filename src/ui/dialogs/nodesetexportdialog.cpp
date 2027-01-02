// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file nodesetexportdialog.cpp
/// \brief Coordinates file selection and the session-bound export.
///

#include "nodesetexportdialog.h"

#include <QFileDialog>
#include <QPropertyAnimation>
#include <QTimer>

#include "messageboxdialog.h"
#include "opcua/nodesetcrawler.h"
#include "opcua/opcuabackend.h"
#include "ui_nodesetexportdialog.h"

///
/// \brief Offers the selected branch when it belongs to an application namespace.
///
NodeSetExportDialog::NodeSetExportDialog(OpcUaBackend *backend, const QString &nodeId,
                                         const QString &path, QWidget *parent)
    : AppBaseDialog(parent), ui(new Ui::NodeSetExportDialog), _backend(backend), _nodeId(nodeId), _path(path)
{
    ui->setupUi(this);
    setupButtonBar(ui->contentArea, ui->buttonBar);
    setMinimumWidth(fontMetrics().averageCharWidth() * 64);
    auto policy = ui->progress->sizePolicy();
    policy.setRetainSizeWhenHidden(true);
    ui->progress->setSizePolicy(policy);
    ui->progress->hide();
    ui->status->setForegroundRole(QPalette::PlaceholderText);
    _fill = new QPropertyAnimation(ui->progress, "value", this);
    _fill->setDuration(200);
    ui->currentNode->setForegroundRole(QPalette::PlaceholderText);
    connect(ui->currentNode, &ElidedLabel::elisionChanged,
            ui->currentNode, &ElidedLabel::updateFullTextToolTip);
    if (!nodeId.startsWith("ns=") || nodeId.startsWith("ns=0;")) {
        ui->scope->setCurrentIndex(1);
        ui->scope->setEnabled(false);
    }
    ui->skipServer->setEnabled(ui->scope->currentIndex() == 1);
    connect(ui->scope, &QComboBox::currentIndexChanged, this,
            [this](int index) { ui->skipServer->setEnabled(index == 1); });
    connect(ui->buttons, &DialogButtonBox::accepted, this, &NodeSetExportDialog::start);
    connect(ui->buttons, &DialogButtonBox::rejected, this, &QDialog::reject);
}

///
/// \brief Releases any unfinished export along with the dialog.
///
NodeSetExportDialog::~NodeSetExportDialog() = default;

///
/// \brief Owns the job until completion or dismissal by the user.
///
void NodeSetExportDialog::start()
{
    const QString path = QFileDialog::getSaveFileName(this, windowTitle(), "Server.NodeSet2.xml",
                                                       tr("OPC UA NodeSet2 (*.xml)"));
    if (path.isEmpty())
        return;
    auto *job = _backend->createNodeSetCrawler(this);
    if (!job)
        return finish(tr("Export is unavailable."), 0, 0);
    ui->options->setEnabled(false);
    ui->buttons->button(DialogButtonBox::Save)->setEnabled(false);
    updateProgress(0, 0, {});
    connect(job, &NodeSetCrawler::progress, this, &NodeSetExportDialog::updateProgress);
    connect(job, &NodeSetCrawler::waitingForReconnect,
            this, &NodeSetExportDialog::updateReconnectState);
    connect(job, &NodeSetCrawler::finished, this, &NodeSetExportDialog::finish);
    const bool branch = ui->scope->currentIndex() == 0;
    NodeSet::Options options;
    options.rootId = branch ? _nodeId : QStringLiteral("ns=0;i=85");
    options.rootPath = branch ? _path : QString();
    options.values = ui->values->isChecked();
    options.dataTypes = ui->dataTypes->isChecked();
    options.skipServer = ui->skipServer->isChecked();
    job->start(options, path);
}

///
/// \brief Keeps the bar indeterminate until hierarchy discovery establishes the export total.
///
void NodeSetExportDialog::updateProgress(int processed, int total, const QString &path)
{
    ui->status->setForegroundRole(QPalette::WindowText);
    const QString format = tr("Processed %1 of %2 discovered nodes");
    ui->status->setText(total == 0 ? tr("Counting nodes… Found %1").arg(processed)
                                   : format.arg(processed).arg(total));
    ui->progress->show();
    advanceBar(processed, total);
    ui->currentNode->setText(path);
    ui->currentNode->updateFullTextToolTip();
}

///
/// \brief Displays a reconnect notice while the export waits for the session to return.
///
void NodeSetExportDialog::updateReconnectState(bool waiting)
{
    if (!waiting)
        return;
    ui->status->setForegroundRole(QPalette::WindowText);
    ui->status->setText(tr("Connection lost. Waiting for reconnection…"));
}

///
/// \brief Interpolates between confirmed counts, including exports with just a few nodes.
///
void NodeSetExportDialog::advanceBar(int processed, int total)
{
    if (!total) {
        ui->progress->setRange(0, 0);
        return;
    }
    constexpr int scale = 10000;
    if (ui->progress->maximum() == 0) {
        ui->progress->setRange(0, scale);
        ui->progress->setValue(0);
    }
    const int target = qint64(processed) * scale / total;
    if (target <= ui->progress->value())
        return;
    _fill->stop();
    _fill->setStartValue(ui->progress->value());
    _fill->setEndValue(target);
    _fill->start();
}

///
/// \brief Distinguishes a failed save from a snapshot with unsupported values.
///
void NodeSetExportDialog::finish(const QString &error, int omitted, int simplified)
{
    if (!error.isEmpty()) {
        MessageBoxDialog::warning(this, windowTitle(), error, DialogButtonBox::Ok);
        reject();
        return;
    }
    ui->buttons->setEnabled(false);
    QTimer::singleShot(_fill->duration() + 200, this,
                       [this, omitted, simplified] { showResult(omitted, simplified); });
}

///
/// \brief Keeps completion visible before displaying any export warnings.
///
void NodeSetExportDialog::showResult(int omitted, int simplified)
{
    if (omitted || simplified) {
        MessageBoxDialog::information(this, windowTitle(),
            tr("Saved with %1 omitted values and %2 substitutions of custom types or references.")
                .arg(omitted).arg(simplified));
    }
    accept();
}

#include "moc_nodesetexportdialog.cpp"
