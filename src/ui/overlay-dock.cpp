// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "ui/overlay-dock.hpp"
#include "controller/overlay-controller.hpp"
#include "model/sources.hpp"
#include "ui/look.hpp"
#include "ui/item-dialog.hpp"
#include "ui/lists-dialog.hpp"
#include "ui/template-editor.hpp"

#include <obs-module.h>

#include <QFileDialog>
#include <QFile>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLineEdit>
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

// A label that never widens the panel: a long title is shortened with "…", whole in the tooltip.
class ElidedLabel : public QLabel {
public:
	using QLabel::QLabel;
	void setFullText(const QString &text)
	{
		setText(text);
		setToolTip(text);
	}
	QSize minimumSizeHint() const override { return QSize(0, QLabel::minimumSizeHint().height()); }
	QSize sizeHint() const override { return QSize(0, QLabel::sizeHint().height()); }

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter painter(this);
		const QRect area = contentsRect();
		painter.setPen(palette().color(foregroundRole()));
		painter.drawText(area, Qt::AlignVCenter | Qt::AlignLeft,
				 fontMetrics().elidedText(text(), Qt::ElideRight, area.width()));
	}
};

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

	// What is on air, how long before it goes out by itself, and the panel's own commands.
	auto *header = new QHBoxLayout;
	header->setSpacing(6);
	dot_ = new QWidget(this);
	dot_->setObjectName("statusDot");
	dot_->setFixedSize(8, 8);
	onAir_ = new ElidedLabel(this);
	onAir_->setObjectName("onAirLabel");
	onAir_->setTextFormat(Qt::PlainText);
	countdown_ = new QLabel(this);
	countdown_->setObjectName("countdown");
	countdown_->setToolTip(text("Dock.Countdown.Tip"));
	// From the left: information, read a file, lists, editor.
	auto *about = look::iconButton(look::icon::info, text("Dock.About.Tip"), QStringLiteral("i"));
	import_ = look::iconButton(look::icon::importCsv, text("Dock.Import.Tip"), QStringLiteral("CSV"));
	auto *import = import_;
	auto *lists = look::iconButton(look::icon::lists, text("Dock.Lists.Tip"), QStringLiteral("L"));
	auto *editor = look::iconButton(look::icon::editor, text("Dock.Editor.Tip"), QStringLiteral("E"));
	header->addWidget(dot_);
	header->addWidget(onAir_, 1);
	header->addWidget(countdown_);
	header->addWidget(about);
	header->addWidget(import);
	header->addWidget(lists);
	header->addWidget(editor);
	column->addLayout(header);

	ready_ = new ElidedLabel(this);
	ready_->setObjectName("muted");
	ready_->setTextFormat(Qt::PlainText);
	column->addWidget(ready_);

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
	take_->setToolTip(text("Dock.Take.Tip").arg(takeKeys().toString(QKeySequence::NativeText)));
	commands->addWidget(previous_);
	commands->addWidget(next_);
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
	connect(import, &QPushButton::clicked, this, &OverlayDock::importCsv);
	connect(editor, &QPushButton::clicked, this, &OverlayDock::showEditor);
	connect(lists, &QPushButton::clicked, this, &OverlayDock::showLists);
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

	auto titleOf = [&project](const QString &id) {
		const auto *item = project.item(id);
		return item ? project.titleOf(*item) : QString();
	};
	if (channel.isOnAir()) {
		QString title = titleOf(channel.onAirItem());
		if (channel.steps() > 1)
			title += QStringLiteral("  ·  ") +
				 text("Dock.Step").arg(channel.step() + 1).arg(channel.steps());
		static_cast<ElidedLabel *>(onAir_)->setFullText(title);
		look::setStyleProperty(onAir_, "state", QStringLiteral("on"));
		look::setStyleProperty(dot_, "state", QStringLiteral("onAir"));
	} else {
		static_cast<ElidedLabel *>(onAir_)->setFullText(text("Dock.NothingOnAir"));
		look::setStyleProperty(onAir_, "state", QStringLiteral("off"));
		look::setStyleProperty(dot_, "state", channel.hasReady() ? QStringLiteral("ready") : QString());
	}
	const qint64 remaining = channel.remainingMs(controller_->now());
	countdown_->setVisible(remaining >= 0);
	if (remaining >= 0) {
		// "» 3,2 s": the next step in that time; "3,2 s": the graphic goes out.
		const QString time = QLocale().toString(remaining / 1000.0, 'f', 1) + QStringLiteral(" s");
		countdown_->setText(channel.lastStep() ? time : QStringLiteral("» ") + time);
		countdown_->setToolTip(text(channel.lastStep() ? "Dock.Countdown.Tip" : "Dock.Countdown.Step.Tip"));
	}
	static_cast<ElidedLabel *>(ready_)->setFullText(
		channel.hasReady() ? text("Dock.Ready").arg(titleOf(channel.readyItem())) : text("Dock.NothingReady"));

	// A link being read: the import button says so.
	import_->setToolTip(controller_->isReading() ? text("Import.Reading") : text("Dock.Import.Tip"));
	const bool hasItems = !project.rundown.isEmpty();
	previous_->setEnabled(controller_->selected() > 0);
	next_->setEnabled(hasItems && controller_->selected() + 1 < project.rundown.size());
	take_->setEnabled(channel.hasReady());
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
	editor_->setWindowFlag(Qt::Window);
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

void OverlayDock::showLists()
{
	if (!controller_)
		return;
	if (!lists_) {
		auto *dialog = new ListsDialog(controller_, window());
		dialog->setWindowFlag(Qt::Window);
		dialog->setAttribute(Qt::WA_DeleteOnClose);
		lists_ = dialog;
	}
	lists_->show();
	lists_->raise();
	lists_->activateWindow();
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
	connect(menu.addAction(text("Dock.Lists.Tip")), &QAction::triggered, this, &OverlayDock::showLists);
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
	if (!controller_)
		return;
	const auto *item = controller_->project().item(itemId);
	if (!item)
		return;
	ItemDialog dialog(controller_->project(), *item, this);
	if (dialog.exec() == QDialog::Accepted && controller_)
		controller_->editRundownItem(dialog.item());
}

void OverlayDock::newItem()
{
	if (!controller_)
		return;
	const auto &project = controller_->project();
	RundownItem item;
	item.id = newId();
	item.templateId = project.templates.isEmpty() ? QString() : project.templates.first().id;
	item.channelId = project.channels.isEmpty() ? QString() : project.channels.first().id;
	ItemDialog dialog(project, item, this);
	if (dialog.exec() == QDialog::Accepted && controller_)
		controller_->addRundownItem(dialog.item());
}

void OverlayDock::shutdown()
{
	delete editor_.data();
	delete lists_.data();
}

void OverlayDock::importCsv()
{
	if (!controller_)
		return;
	// The one place where lists come in: a file (CSV or Excel) or a link (Google Sheets, CSV).
	QMenu menu(this);
	auto *file = menu.addAction(text("Import.File"));
	auto *link = menu.addAction(text("Import.Link"));
	const QAction *chosen = menu.exec(import_->mapToGlobal(QPoint(0, import_->height())));
	if (chosen == file)
		importFile();
	else if (chosen == link)
		importLink();
}

void OverlayDock::importFile()
{
	const QString path = QFileDialog::getOpenFileName(this, text("Import.Title"), QString(), text("Import.Filter"));
	if (path.isEmpty() || !controller_)
		return;
	QString sheet;
	if (sources::isXlsx(path)) {
		// A workbook with more sheets: which one.
		QFile file(path);
		QString error;
		const QStringList sheets = file.open(QIODevice::ReadOnly) ? sources::xlsxSheets(file.readAll(), &error)
									  : QStringList();
		if (sheets.isEmpty()) {
			QMessageBox::warning(
				this, text("Import.Title"),
				text("Import.Failed").arg(path, error.isEmpty() ? file.errorString() : error));
			return;
		}
		sheet = sheets.first();
		if (sheets.size() > 1) {
			bool ok = false;
			sheet = QInputDialog::getItem(this, text("Import.Title"), text("Import.Sheet"), sheets, 0,
						      false, &ok);
			if (!ok)
				return;
		}
	}
	QString error;
	if (!controller_->importFile(path, sheet, &error))
		QMessageBox::warning(this, text("Import.Title"), text("Import.Failed").arg(path, error));
}

void OverlayDock::importLink()
{
	bool ok = false;
	const QString link = QInputDialog::getText(this, text("Import.Link.Title"), text("Import.Link.Label"),
						   QLineEdit::Normal, QString(), &ok)
				     .trimmed();
	if (ok && !link.isEmpty() && controller_)
		controller_->importLink(link);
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
