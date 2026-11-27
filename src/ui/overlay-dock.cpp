// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "ui/overlay-dock.hpp"
#include "controller/overlay-controller.hpp"
#include "ui/look.hpp"
#include "ui/rundown-dialog.hpp"
#include "ui/template-editor.hpp"

#include <obs-module.h>

#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QLocale>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QShortcut>
#include <QTimer>
#include <QVBoxLayout>

namespace quickoverlay {

namespace {
QString text(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

// A small round mark before a rundown item: red on air, orange ready, none otherwise.
QIcon stateMark(const QColor &color)
{
	QPixmap pixmap(16, 16);
	pixmap.setDevicePixelRatio(2.0);
	pixmap.fill(Qt::transparent);
	QPainter painter(&pixmap);
	painter.setRenderHint(QPainter::Antialiasing);
	painter.setPen(Qt::NoPen);
	painter.setBrush(color);
	painter.drawEllipse(QRectF(1, 1, 6, 6));
	return QIcon(pixmap);
}

// The Scaletta and the editor: utility windows that stay above OBS's window, so a click in the
// panel during the show does not send them behind it.
Qt::WindowFlags utilityWindowFlags()
{
	return Qt::Tool | Qt::WindowTitleHint | Qt::WindowSystemMenuHint | Qt::WindowMinMaxButtonsHint |
	       Qt::WindowCloseButtonHint;
}

// TAKE from the keyboard, as in EasyMatrix: Ctrl+Return (⌘ on the Mac).
QKeySequence takeKeys()
{
	return QKeySequence(Qt::CTRL | Qt::Key_Return);
}
} // namespace

OverlayDock::OverlayDock(OverlayController *controller, QWidget *parent) : QWidget(parent), controller_(controller)
{
	setObjectName("quickOverlay");
	setAttribute(Qt::WA_StyledBackground);
	setStyleSheet(look::styleSheet());

	auto *column = new QVBoxLayout(this);
	column->setContentsMargins(8, 6, 8, 8);
	column->setSpacing(6);

	// The panel's own commands, on the right. What is on air and what is ready: the rundown's dots.
	auto *header = new QHBoxLayout;
	header->setSpacing(6);
	// From the left: information, the Scaletta, the editor.
	auto *about = look::iconButton(look::icon::info, text("Dock.About.Tip"), QStringLiteral("i"));
	auto *lists = look::iconButton(look::icon::lists, text("Dock.Lists.Tip"), QStringLiteral("L"));
	auto *editor = look::iconButton(look::icon::editor, text("Dock.Editor.Tip"), QStringLiteral("E"));
	header->addStretch(1);
	header->addWidget(about);
	header->addWidget(lists);
	header->addWidget(editor);
	column->addLayout(header);

	rundown_ = new QListWidget(this);
	rundown_->setToolTip(text("Dock.Rundown.Tip"));
	rundown_->setUniformItemSizes(true);
	// Dragged to reorder; right click for the item's commands.
	rundown_->setDragDropMode(QAbstractItemView::InternalMove);
	rundown_->setDefaultDropAction(Qt::MoveAction);
	rundown_->setContextMenuPolicy(Qt::CustomContextMenu);
	column->addWidget(rundown_, 1);

	// The operator's flow from left to right: choose (previous, next), TAKE, Continue, and Clear
	// last, at the edge, away from TAKE.
	auto *commands = new QHBoxLayout;
	commands->setSpacing(6);
	previous_ = look::iconButton(look::icon::previous, text("Dock.Previous.Tip"), QStringLiteral("<"));
	next_ = look::iconButton(look::icon::next, text("Dock.Next.Tip"), QStringLiteral(">"));
	continue_ = look::iconButton(look::icon::continueStep, text("Dock.Continue.Tip"), QStringLiteral(">>"));
	clear_ = look::iconButton(look::icon::clear, text("Dock.Clear.Tip"), QStringLiteral("X"));
	take_ = new QPushButton(text("Dock.Take"), this);
	take_->setObjectName("take");
	takeTip_ = text("Dock.Take.Tip").arg(takeKeys().toString(QKeySequence::NativeText));
	take_->setToolTip(takeTip_);
	// Between choosing and TAKE: the step on air and its time ("1/3 · » 6,5 s").
	countdown_ = new QLabel(this);
	countdown_->setObjectName("countdown");
	countdown_->setAlignment(Qt::AlignCenter);
	commands->addWidget(previous_);
	commands->addWidget(next_);
	commands->addStretch(1);
	commands->addWidget(countdown_);
	commands->addStretch(1);
	commands->addWidget(take_);
	commands->addWidget(continue_);
	commands->addWidget(clear_);
	column->addLayout(commands);

	auto *shortcut = new QShortcut(takeKeys(), this);
	shortcut->setContext(Qt::WidgetWithChildrenShortcut);

	connect(previous_, &QPushButton::clicked, controller, &OverlayController::previous);
	connect(next_, &QPushButton::clicked, controller, &OverlayController::next);
	connect(continue_, &QPushButton::clicked, controller, &OverlayController::continueStep);
	connect(clear_, &QPushButton::clicked, controller, &OverlayController::clear);
	connect(take_, &QPushButton::clicked, controller, &OverlayController::take);
	connect(shortcut, &QShortcut::activated, controller, &OverlayController::take);
	connect(editor, &QPushButton::clicked, this, &OverlayDock::showEditor);
	connect(lists, &QPushButton::clicked, this, [this] { showLists(); });
	connect(about, &QPushButton::clicked, this, &OverlayDock::showAbout);
	connect(rundown_, &QListWidget::currentRowChanged, this, [this](int row) {
		if (controller_ && row >= 0 && row != controller_->selected())
			controller_->select(row);
	});
	// A double click edits the item.
	connect(rundown_, &QListWidget::itemDoubleClicked, this,
		[this](QListWidgetItem *row) { editItem(row->data(Qt::UserRole).toString()); });
	connect(rundown_, &QWidget::customContextMenuRequested, this, &OverlayDock::showRundownMenu);
	// A drop moves the row in the list; the controller moves the item, and the list follows it.
	connect(rundown_->model(), &QAbstractItemModel::rowsMoved, this,
		[this](const QModelIndex &, int start, int, const QModelIndex &, int row) {
			if (!controller_)
				return;
			const int to = row > start ? row - 1 : row;
			QTimer::singleShot(0, controller_, [c = controller_, start, to] {
				if (c)
					c->moveRundownItem(start, to);
			});
		});
	connect(controller, &OverlayController::stateChanged, this, &OverlayDock::refresh);
	// A link read in the background: only a failure is worth a word.
	connect(controller, &OverlayController::listRead, this, [this](bool ok, const QString &message) {
		if (!ok)
			QMessageBox::warning(this, text("Import.Link.Title"), message);
	});
	refresh();
}

void OverlayDock::rebuildRundown()
{
	const auto &project = controller_->project();
	// Rebuilt only when titles or order change: the cursor and the marks are updated in place.
	QByteArray signature;
	for (const auto &item : project.rundown)
		signature += item.id.toUtf8() + '\x1f' + project.titleOf(item).toUtf8() + '\x1e';
	if (signature == shownRundown_ && rundown_->count() == project.rundown.size())
		return;
	shownRundown_ = signature;
	const QSignalBlocker block(rundown_);
	rundown_->clear();
	for (const auto &item : project.rundown) {
		const auto *t = project.findTemplate(item.templateId);
		auto *row = new QListWidgetItem(project.titleOf(item), rundown_);
		row->setToolTip(t ? t->name : QString());
		row->setData(Qt::UserRole, item.id);
	}
}

void OverlayDock::refresh()
{
	if (!controller_)
		return;
	rebuildRundown();
	const auto &project = controller_->project();
	const auto &channel = controller_->channel();

	const QIcon none = stateMark(Qt::transparent);
	const QIcon onAir = stateMark(look::onAir);
	const QIcon ready = stateMark(look::pending);
	for (int i = 0; i < rundown_->count(); ++i) {
		auto *row = rundown_->item(i);
		const QString id = row->data(Qt::UserRole).toString();
		row->setIcon(channel.isOnAir() && id == channel.onAirItem()    ? onAir
			     : channel.hasReady() && id == channel.readyItem() ? ready
									       : none);
	}
	{
		const QSignalBlocker block(rundown_);
		rundown_->setCurrentRow(controller_->selected());
	}

	// The step on air, when the title has more than one, and the time before the next step or
	// the exit: "1/3 · » 6,5 s", "3/3 · 2,0 s", "6,5 s".
	QStringList parts;
	QStringList tips;
	if (channel.isOnAir() && channel.steps() > 1) {
		parts.append(QStringLiteral("%1/%2").arg(channel.step() + 1).arg(channel.steps()));
		tips.append(text("Dock.Step").arg(channel.step() + 1).arg(channel.steps()));
	}
	const qint64 remaining = channel.isOnAir() ? channel.remainingMs(controller_->now()) : -1;
	if (remaining >= 0) {
		const QString time = QLocale().toString(remaining / 1000.0, 'f', 1) + QStringLiteral(" s");
		parts.append(channel.lastStep() ? time : QStringLiteral("» ") + time);
		tips.append(text(channel.lastStep() ? "Dock.Countdown.Tip" : "Dock.Countdown.Step.Tip"));
	}
	countdown_->setText(parts.join(QStringLiteral(" · ")));
	countdown_->setToolTip(tips.join(QLatin1Char('\n')));
	countdown_->setVisible(!parts.isEmpty());

	const bool hasItems = !project.rundown.isEmpty();
	previous_->setEnabled(controller_->selected() > 0);
	next_->setEnabled(hasItems && controller_->selected() + 1 < project.rundown.size());
	// TAKE puts on air what is ready, or, on the title on air, applies what changed in it.
	const bool selectedOnAir = channel.isOnAir() && controller_->selected() >= 0 &&
				   controller_->selected() < project.rundown.size() &&
				   project.rundown[controller_->selected()].id == channel.onAirItem();
	// Greyed when there is no transition to make: nothing ready, and the title on air unchanged.
	const bool updating = selectedOnAir && !channel.hasReady();
	take_->setEnabled(channel.hasReady() || (updating && controller_->canUpdate()));
	take_->setToolTip(updating ? text(controller_->canUpdate() ? "Dock.Update.Tip" : "Dock.Update.None")
				   : takeTip_);
	continue_->setEnabled(channel.isOnAir());
	clear_->setEnabled(channel.isOnAir());
}

void OverlayDock::showEditor()
{
	if (!controller_)
		return;
	if (editor_) {
		editor_->show();
		editor_->raise();
		editor_->activateWindow();
		return;
	}
	// Not modal and not a child window of the panel: it stays open beside OBS during the show.
	editor_ = new TemplateEditor(controller_, window());
	// A utility window: it stays above OBS while the operator works in the panel.
	editor_->setWindowFlags(utilityWindowFlags());
	connect(editor_, &QDialog::finished, this, [this] {
		TemplateEditor *closing = editor_;
		editor_ = nullptr;
		if (!closing)
			return;
		// The preview stops drawing now; the window goes once libobs-opengl has nothing queued for it.
		closing->retirePreview();
		QTimer::singleShot(150, closing, &QObject::deleteLater);
	});
	editor_->show();
}

RundownDialog *OverlayDock::showLists()
{
	if (!controller_)
		return nullptr;
	if (!lists_) {
		auto *dialog = new RundownDialog(controller_, window());
		dialog->setWindowFlags(utilityWindowFlags());
		dialog->setAttribute(Qt::WA_DeleteOnClose);
		lists_ = dialog;
	}
	lists_->show();
	lists_->raise();
	lists_->activateWindow();
	return lists_;
}

void OverlayDock::showRundownMenu(const QPoint &at)
{
	if (!controller_)
		return;
	auto *row = rundown_->itemAt(at);
	const QString id = row ? row->data(Qt::UserRole).toString() : QString();
	QMenu menu(this);
	if (!id.isEmpty()) {
		connect(menu.addAction(text("Rundown.Edit")), &QAction::triggered, this, [this, id] { editItem(id); });
		connect(menu.addAction(text("Rundown.Duplicate")), &QAction::triggered, controller_,
			[c = controller_, id] { c->duplicateRundownItem(id); });
		const int index = rundown_->row(row);
		auto *up = menu.addAction(text("Rundown.MoveUp"));
		up->setEnabled(index > 0);
		connect(up, &QAction::triggered, controller_,
			[c = controller_, index] { c->moveRundownItem(index, index - 1); });
		auto *down = menu.addAction(text("Rundown.MoveDown"));
		down->setEnabled(index + 1 < rundown_->count());
		connect(down, &QAction::triggered, controller_,
			[c = controller_, index] { c->moveRundownItem(index, index + 1); });
	}
	connect(menu.addAction(text("Rundown.New")), &QAction::triggered, this, &OverlayDock::newItem);
	connect(menu.addAction(text("Rundown.Open")), &QAction::triggered, this, [this] { showLists(); });
	if (!id.isEmpty()) {
		menu.addSeparator();
		auto *remove = menu.addAction(text("Rundown.Remove"));
		// The title on air stays on air; only its place in the rundown goes.
		connect(remove, &QAction::triggered, controller_, [c = controller_, id] { c->removeRundownItem(id); });
	}
	menu.exec(rundown_->viewport()->mapToGlobal(at));
}

void OverlayDock::editItem(const QString &itemId)
{
	// Items are edited in the Scaletta, on their row.
	if (auto *dialog = showLists())
		dialog->focusItem(itemId);
}

void OverlayDock::newItem()
{
	if (auto *dialog = showLists())
		dialog->addRow();
}

void OverlayDock::shutdown()
{
	delete editor_.data();
	delete lists_.data();
}

void OverlayDock::showAbout()
{
	QMessageBox box(this);
	box.setStyleSheet(look::styleSheet());
	box.setWindowTitle(text("About.Title"));
	box.setTextFormat(Qt::RichText);
	box.setText(
		text("About.Text").arg(QStringLiteral(QUICKOVERLAY_VERSION), QStringLiteral(QUICKOVERLAY_TESTED_OBS)));
	box.exec();
}

} // namespace quickoverlay
