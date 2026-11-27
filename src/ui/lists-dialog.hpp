// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// The lists, written in a table: rows and columns added, removed and renamed, cells edited in
// place, a CSV read or read again, rows added to the rundown. Not modal, like the editor. A
// correction is live: what is ready shows it at once, what is on air at the next TAKE.
#pragma once

#include "model/project.hpp"

#include <QDialog>
#include <QPointer>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

namespace quickoverlay {

class OverlayController;

class ListsDialog final : public QDialog {
	Q_OBJECT

public:
	explicit ListsDialog(OverlayController *controller, QWidget *parent = nullptr);

private:
	void refresh();
	void rebuildTable();
	const DataList *currentList() const;
	// Applies `change` to a copy of the current list and hands it to the controller.
	template<typename Change> void editList(Change change);
	QStringList selectedRowIds() const;

	QPointer<OverlayController> controller_;
	QString listId_;
	QByteArray shown_; // The list as the table shows it: rebuilt only when it changed elsewhere.
	bool updating_ = false;
	QComboBox *lists_ = nullptr;
	QLineEdit *name_ = nullptr;
	QLabel *source_ = nullptr;
	QPushButton *reload_ = nullptr;
	QCheckBox *header_ = nullptr;
	QPushButton *removeList_ = nullptr;
	QTableWidget *table_ = nullptr;
	QPushButton *removeRows_ = nullptr;
	QPushButton *removeColumn_ = nullptr;
	QPushButton *toRundown_ = nullptr;
};

} // namespace quickoverlay
