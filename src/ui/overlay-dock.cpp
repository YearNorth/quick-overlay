// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "ui/overlay-dock.hpp"
#include "controller/overlay-controller.hpp"
#include "obs/overlay-renderer.hpp"
#include "ui/about.hpp"
#include "ui/look.hpp"
#include "ui/rundown-dialog.hpp"
#include "ui/template-editor.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <memory>

#include <QComboBox>
#include <QDialog>
#include <QGridLayout>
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
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QVBoxLayout>

namespace quickoverlay {

namespace {
QString text(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

// What a rundown row shows before its title: a red dot on air, an orange one ready.
enum RowState { Idle = 0, Ready = 1, OnAir = 2 };
constexpr int StateRole = Qt::UserRole + 1;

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

// OBS's transitions by name, in OBS's order.
QStringList obsTransitions()
{
	QStringList names;
	obs_frontend_source_list list = {};
	obs_frontend_get_transitions(&list);
	for (size_t i = 0; i < list.sources.num; ++i)
		names.append(QString::fromUtf8(obs_source_get_name(list.sources.array[i])));
	obs_frontend_source_list_free(&list);
	return names;
}

QString obsCurrentTransition()
{
	QString name;
	if (obs_source_t *t = obs_frontend_get_current_transition()) {
		name = QString::fromUtf8(obs_source_get_name(t));
		obs_source_release(t);
	}
	return name;
}

} // namespace

// The suite's list row, the same in every panel (TimeManager's timers too): 28 px; the selected row
// with the panel's raised background and a 1 px accent border, whether the list has the focus or not
// (macOS's own focus ring changes colour with the focus); a 6 px state dot 10 px from the edge; the
// text 24 px from the edge, shortened with "…".
class RundownRowDelegate : public QStyledItemDelegate {
public:
	using QStyledItemDelegate::QStyledItemDelegate;

	void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
	{
		p->save();
		p->setRenderHint(QPainter::Antialiasing);
		if (option.state & QStyle::State_Selected) {
			p->setPen(QPen(look::accent, 1));
			p->setBrush(look::surfaceHigh);
			p->drawRoundedRect(QRectF(option.rect).adjusted(1.5, 1.5, -1.5, -1.5), 4, 4);
		}
		const QRect area = option.rect.adjusted(10, 0, -10, 0);
		const int state = index.data(StateRole).toInt();
		if (state != Idle) {
			p->setPen(Qt::NoPen);
			p->setBrush(state == OnAir ? look::onAir : look::pending);
			p->drawEllipse(QRectF(area.left(), option.rect.center().y() - 2.5, 6, 6));
		}
		p->setPen(look::text);
		p->setFont(option.font);
		const QRect textRect = area.adjusted(14, 0, 0, 0); // Text at 24 px.
		p->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft,
			    QFontMetrics(option.font)
				    .elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight, textRect.width()));
		p->restore();
	}

	QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
	{
		QSize size = QStyledItemDelegate::sizeHint(option, index);
		size.setHeight(28);
		return size;
	}
};

// The transition under way, red on the panel's track. Drawn here: macOS draws a QProgressBar
// natively, in the system's accent colour, whatever the style sheet says.
class TakeBar : public QWidget {
public:
	using QWidget::QWidget;
	void setValue(float value)
	{
		if (value == value_)
			return;
		value_ = value;
		update();
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		p.setPen(Qt::NoPen);
		p.setBrush(look::surfaceHigh);
		p.drawRoundedRect(QRectF(rect()), 1, 1);
		p.setBrush(look::onAir);
		p.drawRoundedRect(QRectF(0, 0, width() * value_, height()), 1, 1);
	}

private:
	float value_ = 0.0f;
};

OverlayDock::OverlayDock(OverlayController *controller, QWidget *parent) : QWidget(parent), controller_(controller)
{
	setObjectName("quickOverlay");
	setAttribute(Qt::WA_StyledBackground);
	setStyleSheet(look::styleSheet());

	auto *column = new QVBoxLayout(this);
	column->setContentsMargins(8, 6, 8, 8);
	column->setSpacing(6);

	// The header: on the left the rundown's cursor (previous, next), in the middle the step on air
	// and its time ("1/3  » 6,5 s"), on the right the panel's own commands. What is on air and
	// what is ready: the rundown's dots.
	auto *header = new QGridLayout;
	header->setHorizontalSpacing(6);
	previous_ = look::iconButton(look::icon::previous, text("Dock.Previous.Tip"), QStringLiteral("<"));
	next_ = look::iconButton(look::icon::next, text("Dock.Next.Tip"), QStringLiteral(">"));
	auto *cursor = new QHBoxLayout;
	cursor->setSpacing(6);
	cursor->addWidget(previous_);
	cursor->addWidget(next_);
	cursor->addStretch(1);
	step_ = new QLabel(this);
	step_->setObjectName("step");
	countdown_ = new QLabel(this);
	countdown_->setObjectName("countdown");
	auto *onAir = new QHBoxLayout;
	onAir->setSpacing(6);
	onAir->addWidget(step_);
	onAir->addWidget(countdown_);
	// From the left: information, the Scaletta, the editor.
	auto *about = look::iconButton(look::icon::info, text("About.Button.Tip"), QStringLiteral("i"));
	about->setObjectName("about");
	auto *lists = look::iconButton(look::icon::lists, text("Dock.Lists.Tip"), QStringLiteral("L"));
	auto *editor = look::iconButton(look::icon::editor, text("Dock.Editor.Tip"), QStringLiteral("E"));
	auto *tools = new QHBoxLayout;
	tools->setSpacing(6);
	tools->addStretch(1);
	tools->addWidget(about);
	tools->addWidget(lists);
	tools->addWidget(editor);
	// Two sides of equal width: the step stays in the middle of the panel.
	header->addLayout(cursor, 0, 0);
	header->addLayout(onAir, 0, 1);
	header->addLayout(tools, 0, 2);
	header->setColumnStretch(0, 1);
	header->setColumnStretch(2, 1);
	column->addLayout(header);

	rundown_ = new QListWidget(this);
	rundown_->setToolTip(text("Dock.Rundown.Tip"));
	rundown_->setUniformItemSizes(true);
	rundown_->setItemDelegate(new RundownRowDelegate(rundown_));
	// Dragged to reorder; right click for the item's commands.
	rundown_->setDragDropMode(QAbstractItemView::InternalMove);
	rundown_->setDefaultDropAction(Qt::MoveAction);
	rundown_->setContextMenuPolicy(Qt::CustomContextMenu);
	column->addWidget(rundown_, 1);

	// The suite's TAKE row, only for putting on air: the transition, which takes the room left,
	// TAKE, Continue, and Clear last, at the edge; the same space between all of them.
	auto *commands = new QHBoxLayout;
	commands->setSpacing(6);
	// Only the kind: the duration is OBS's, set in OBS.
	transition_ = new QComboBox(this);
	transition_->setObjectName("transition");
	transition_->setAccessibleName(text("Dock.Transition.Name"));
	transition_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	transition_->setMinimumContentsLength(3);
	connect(transition_, &QComboBox::activated, this, [this](int index) {
		if (controller_)
			controller_->setTransition(transition_->itemData(index).toString());
	});
	continue_ = look::iconButton(look::icon::continueStep, text("Dock.Continue.Tip"), QStringLiteral(">>"));
	clear_ = look::iconButton(look::icon::clear, text("Dock.Clear.Tip"), QStringLiteral("X"));
	take_ = new QPushButton(text("Dock.Take"), this);
	take_->setObjectName("take");
	takeTip_ = text("Dock.Take.Tip").arg(takeKeys().toString(QKeySequence::NativeText));
	take_->setToolTip(takeTip_);
	take_->setMinimumSize(72, 26); // The suite's TAKE: never narrower, never the whole row.
	commands->addWidget(transition_, 1);
	commands->addWidget(take_);
	commands->addWidget(continue_);
	commands->addWidget(clear_);
	// The transition under way, as under EasyMatrix's TAKE.
	auto *commandsColumn = new QVBoxLayout;
	commandsColumn->setContentsMargins(0, 0, 0, 0);
	commandsColumn->setSpacing(3);
	commandsColumn->addLayout(commands);
	progress_ = new TakeBar(this);
	progress_->setFixedHeight(3);
	// Its room is kept when hidden, so the panel does not jump at every TAKE.
	auto policy = progress_->sizePolicy();
	policy.setRetainSizeWhenHidden(true);
	progress_->setSizePolicy(policy);
	progress_->hide();
	commandsColumn->addWidget(progress_);
	column->addLayout(commandsColumn);
	progressTimer_ = new QTimer(this);
	progressTimer_->setInterval(30);
	connect(progressTimer_, &QTimer::timeout, this, [this] {
		const float progress = renderer_ ? renderer_->progress() : -1.0f;
		progress_->setVisible(progress >= 0.0f);
		progress_->setValue(qMax(0.0f, progress));
		if (progress < 0.0f)
			progressTimer_->stop();
	});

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
	connect(controller, &OverlayController::transitionChosen, this, &OverlayDock::refreshTransition);
	// A link read in the background: only a failure is worth a word.
	connect(controller, &OverlayController::listRead, this, [this](bool ok, const QString &message) {
		if (!ok)
			QMessageBox::warning(this, text("Import.Link.Title"), message);
	});
	refresh();
	refreshTransition();
}

void OverlayDock::setRenderer(OverlayRenderer *renderer)
{
	renderer_ = renderer;
	if (renderer)
		connect(renderer, &OverlayRenderer::transitionStarted, progressTimer_, [this] { progressTimer_->start(); });
}

void OverlayDock::refreshTransition()
{
	if (!controller_)
		return;
	const QString own = controller_->transition();
	const QStringList names = obsTransitions();
	const QString current = obsCurrentTransition();
	// Its own one, while OBS has it; otherwise Follow Program, as the renderer does.
	const bool hasOwn = !own.isEmpty() && names.contains(own);
	const QSignalBlocker block(transition_);
	transition_->clear();
	transition_->addItem(text("Dock.Transition.Follow"), QString());
	transition_->setItemData(0, text("Dock.Transition.Follow.Tip").arg(current), Qt::ToolTipRole);
	for (const auto &name : names)
		transition_->addItem(name, name);
	transition_->setCurrentIndex(hasOwn ? transition_->findData(own) : 0);
	transition_->setToolTip(hasOwn ? text("Dock.Transition.Own.Tip").arg(own)
				       : text("Dock.Transition.Follow.Tip").arg(current));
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

	for (int i = 0; i < rundown_->count(); ++i) {
		auto *row = rundown_->item(i);
		const QString id = row->data(Qt::UserRole).toString();
		row->setData(StateRole, channel.isOnAir() && id == channel.onAirItem()    ? OnAir
					: channel.hasReady() && id == channel.readyItem() ? Ready
											  : Idle);
	}
	{
		const QSignalBlocker block(rundown_);
		rundown_->setCurrentRow(controller_->selected());
	}

	// The step on air, when the title has more than one ("1/3", white), and the time before the
	// next step or the exit ("» 6,5 s", "2,0 s", orange).
	const bool steps = channel.isOnAir() && channel.steps() > 1;
	step_->setVisible(steps);
	if (steps) {
		step_->setText(QStringLiteral("%1/%2").arg(channel.step() + 1).arg(channel.steps()));
		step_->setToolTip(text("Dock.Step").arg(channel.step() + 1).arg(channel.steps()));
	}
	const qint64 remaining = channel.isOnAir() ? channel.remainingMs(controller_->now()) : -1;
	countdown_->setVisible(remaining >= 0);
	if (remaining >= 0) {
		const QString time = QLocale().toString(remaining / 1000.0, 'f', 1) + QStringLiteral(" s");
		countdown_->setText(channel.lastStep() ? time : QStringLiteral("» ") + time);
		countdown_->setToolTip(text(channel.lastStep() ? "Dock.Countdown.Tip" : "Dock.Countdown.Step.Tip"));
	}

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
		// "…": it asks first, as in the Scaletta.
		auto *remove = menu.addAction(text("Rundown.Remove") + QStringLiteral("…"));
		// The title on air stays on air; only its place in the rundown goes.
		connect(remove, &QAction::triggered, this, [this, id] {
			if (!controller_)
				return;
			const auto *item = controller_->project().item(id);
			if (!item)
				return;
			if (look::confirm(this, text("Rundown.Title"),
					  text("Rundown.RemoveRow.Confirm").arg(controller_->project().titleOf(*item)),
					  text("Common.Delete")) &&
			    controller_)
				controller_->removeRundownItem(id);
		});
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
	progressTimer_->stop();
	renderer_ = nullptr;
	delete editor_.data();
	delete lists_.data();
}

void OverlayDock::showAbout()
{
	std::unique_ptr<QDialog> dialog(about::createDialog(
		this, {QStringLiteral("QuickOverlay"), QStringLiteral(QUICKOVERLAY_VERSION),
		       QStringLiteral(QUICKOVERLAY_TESTED_OBS), QString::fromUtf8(obs_get_version_string()),
		       QStringLiteral("https://github.com/YearNorth/quick-overlay"), look::styleSheet()}));
	dialog->exec();
}

} // namespace quickoverlay
