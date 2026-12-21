// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file nodesetexportdialog.h
/// \brief Options and progress for one NodeSet export.
///

#pragma once

#include "appbasedialog.h"
#include <memory>

class OpcUaBackend;
class QPropertyAnimation;
namespace Ui { class NodeSetExportDialog; }

class NodeSetExportDialog : public AppBaseDialog
{
    Q_OBJECT

public:
    ///
    /// \brief Offers the selected branch when it belongs to an application namespace.
    ///
    NodeSetExportDialog(OpcUaBackend *backend, const QString &nodeId,
                    const QString &path, QWidget *parent);

    ///
    /// \brief Releases any unfinished export along with the dialog.
    ///
    ~NodeSetExportDialog() override;

private:
    void start();
    Q_SLOT void updateProgress(int processed, int total, const QString &path);
    void updateReconnectState(bool waiting);
    void advanceBar(int processed, int total);
    void finish(const QString &error, int omitted, int simplified);
    void showResult(int omitted, int simplified);

    std::unique_ptr<Ui::NodeSetExportDialog> ui;
    QPropertyAnimation *_fill;
    OpcUaBackend *_backend;
    QString _nodeId;
    QString _path;
};
