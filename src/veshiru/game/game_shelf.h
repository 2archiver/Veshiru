// SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QItemSelection>
#include <QListView>
#include <QMouseEvent>
#include <QString>

class GameShelfDelegate;
class GameListModel;
class QKeyEvent;
class QPaintEvent;
class QResizeEvent;
class QWheelEvent;

/**
 * nx2-flow style game shelf: a horizontal row of game "cases" laid out with QListView IconMode,
 * overlaid with a deep-navy Veshiru-blue shelf surface, edge fades, a controller-style action
 * bar (A Play / X Flip / Y Options / L/R Shelf), and a page counter.
 *
 * The center-selected case is highlighted by the delegate (blue glow); side cases are laid out
 * flat by QListView at the same size, with edge fades giving a depth cue. The selected item
 * always scrolls to center on selection change.
 */
class GameShelf : public QListView {
    Q_OBJECT

public:
    explicit GameShelf(QWidget* parent = nullptr);

    void SetModel(GameListModel* model);
    void ApplyFilter(const QString& edit_filter_text, GameListModel* model);
    void UpdateIconSize();

    QModelIndex indexAt(const QPoint& point) const override;

signals:
    void GameActivated(const QModelIndex& index);
    void ContextMenuRequested(const QPoint& pos);

protected:
    void wheelEvent(QWheelEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void selectionChanged(const QItemSelection& selected,
                          const QItemSelection& deselected) override;

private:
    void ScrollToSelected();

    GameShelfDelegate* m_delegate = nullptr;
};
