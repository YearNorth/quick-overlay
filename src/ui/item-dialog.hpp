// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// One rundown item: its label, template, data (a list row, values of its own over the row's, or
// only its own values) and its auto out (the template's, by hand, or its own time).
#pragma once

#include "model/project.hpp"

#include <QDialog>

class QComboBox;
class QDoubleSpinBox;
class QLineEdit;
class QTableWidget;

namespace quickoverlay {

class ItemDialog final : public QDialog {
	Q_OBJECT

public:
	ItemDialog(const Project &project, const RundownItem &item, QWidget *parent = nullptr);
	RundownItem item() const { return item_; }

private:
	void refreshRows();
	void refreshFields();
	void refreshAutoOut();

	const Project &project_;
	RundownItem item_;
	bool updating_ = false;
	QLineEdit *label_ = nullptr;
	QComboBox *template_ = nullptr;
	QComboBox *list_ = nullptr;
	QComboBox *row_ = nullptr;
	QTableWidget *fields_ = nullptr;
	QComboBox *autoOutMode_ = nullptr;
	QDoubleSpinBox *autoOut_ = nullptr;
};

} // namespace quickoverlay
