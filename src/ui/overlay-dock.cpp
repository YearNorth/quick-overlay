// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "ui/overlay-dock.hpp"
#include "controller/overlay-controller.hpp"
#include "obs/overlay-renderer.hpp"
#include "ui/look.hpp"
#include "ui/rundown-dialog.hpp"
#include "ui/template-editor.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QComboBox>
#include <QEvent>
#include <QFormLayout>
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
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidgetAction>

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

namespace {
// As EasyMatrix's: OBS's duration, the same for its TAKE.
constexpr int minTransitionMs = 0;
constexpr int maxTransitionMs = 20000;
} // namespace

OverlayDock::OverlayDock(OverlayController *controller, QWidget *parent) : QWidget(parent), controller_(controller)
{
	setObjectName("quickOverlay");
	setAttribute(Qt::WA_StyledBackground);
	setStyleSheet(look::styleSheet());

	auto *column = new QVBoxLayout(this);
	column->setContentsMargins(8, 6, 8, 8);
	column->setSpacing(6);

	// On the left the step on air and its time ("1/3  » 6,5 s"); on the right the panel's own
	// commands. What is on air and what is ready: the rundown's dots.
	auto *header = new QHBoxLayout;
	header->setSpacing(6);
	step_ = new QLabel(this);
	step_->setObjectName("step");
	countdown_ = new QLabel(this);
	countdown_->setObjectName("countdown");
	header->addWidget(step_);
	header->addWidget(countdown_);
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

	// The suite's TAKE row, as EasyMatrix's: what prepares on the left (previous, next, the
	// transition, which takes the room left), TAKE, Continue, and Clear last, at the edge, apart.
	auto *commands = new QHBoxLayout;
	commands->setSpacing(6);
	transition_ = new QPushButton(this);
	transition_->setObjectName("transitionButton");
	transition_->setIcon(look::lineIcon(look::icon::transition));
	transition_->setIconSize(QSize(14, 14));
	transition_->setAccessibleName(text("Dock.Transition.Name"));
	transition_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	// A narrow panel shortens the name with "…" rather than cutting it.
	transition_->installEventFilter(this);
	auto *transitionMenu = new QMenu(transition_);
	auto *transitionPane = new QWidget;
	auto *transitionForm = new QFormLayout(transitionPane);
	transitionForm->setContentsMargins(8, 6, 8, 6);
	transitions_ = new QComboBox(transitionPane);
	transitions_->setToolTip(text("Dock.Transitions.Tip"));
	duration_ = new QSpinBox(transitionPane);
	duration_->setRange(minTransitionMs, maxTransitionMs);
	duration_->setSingleStep(100);
	duration_->setSuffix(QStringLiteral(" ms"));
	duration_->setToolTip(text("Dock.Duration.Tip"));
	transitionForm->addRow(text("Dock.Transition"), transitions_);
	transitionForm->addRow(text("Dock.Duration"), duration_);
	auto *transitionAction = new QWidgetAction(transitionMenu);
	transitionAction->setDefaultWidget(transitionPane);
	transitionMenu->addAction(transitionAction);
	connect(transition_, &QPushButton::clicked, this, [this, transitionMenu] {
		refreshTransition();
		transitionMenu->exec(transition_->mapToGlobal(QPoint(0, transition_->height())));
		// The duration may still be in the editor when the menu closes.
		if (duration_->value() != obs_frontend_get_transition_duration())
			obs_frontend_set_transition_duration(duration_->value());
		refreshTransition();
	});
	connect(transitions_, &QComboBox::activated, this, [this](int index) {
		if (controller_)
			controller_->setTransition(transitions_->itemData(index).toString());
	});
	connect(duration_, &QSpinBox::editingFinished, this, [this] {
		if (duration_->value() != obs_frontend_get_transition_duration())
			obs_frontend_set_transition_duration(duration_->value());
		refreshTransition();
	});
	previous_ = look::iconButton(look::icon::previous, text("Dock.Previous.Tip"), QStringLiteral("<"));
	next_ = look::iconButton(look::icon::next, text("Dock.Next.Tip"), QStringLiteral(">"));
	continue_ = look::iconButton(look::icon::continueStep, text("Dock.Continue.Tip"), QStringLiteral(">>"));
	clear_ = look::iconButton(look::icon::clear, text("Dock.Clear.Tip"), QStringLiteral("X"));
	take_ = new QPushButton(text("Dock.Take"), this);
	take_->setObjectName("take");
	takeTip_ = text("Dock.Take.Tip").arg(takeKeys().toString(QKeySequence::NativeText));
	take_->setToolTip(takeTip_);
	take_->setMinimumSize(72, 26); // The suite's TAKE: never narrower, never the whole row.
	commands->addWidget(previous_);
	commands->addWidget(next_);
	commands->addWidget(transition_, 1);
	commands->addWidget(take_);
	commands->addWidget(continue_);
	commands->addSpacing(6); // Clear apart from TAKE.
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
	// Its own one, while OBS has it; otherwise the one chosen in OBS, as the renderer does.
	const bool hasOwn = !own.isEmpty() && names.contains(own);
	{
		const QSignalBlocker block(transitions_);
		transitions_->clear();
		transitions_->addItem(text("Dock.Transition.FollowObs").arg(current), QString());
		for (const auto &name : names)
			transitions_->addItem(name, name);
		transitions_->setCurrentIndex(hasOwn ? transitions_->findData(own) : 0);
	}
	const int ms = obs_frontend_get_transition_duration();
	if (!duration_->hasFocus()) {
		const QSignalBlocker block(duration_);
		duration_->setValue(ms);
	}
	// The button says what TAKE will do: the transition and its duration.
	transitionText_ = QStringLiteral("%1 · %2 ms ▾").arg(hasOwn ? own : current).arg(ms);
	elideTransition();
	transition_->setToolTip(transitionText_.chopped(2) + QStringLiteral("\n") +
				text(hasOwn ? "Dock.Transition.Own.Tip" : "Dock.Transition.Obs.Tip"));
}

bool OverlayDock::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == transition_ && event->type() == QEvent::Resize)
		elideTransition();
	return QWidget::eventFilter(watched, event);
}

void OverlayDock::elideTransition()
{
	// The room for text: the button less its icon and the padding of the style sheet.
	const int room = transition_->width() - transition_->iconSize().width() - 26;
	const QString shown = transition_->fontMetrics().elidedText(transitionText_, Qt::ElideRight, qMax(0, room));
	// Too narrow for a few letters: the icon alone, the name in the tooltip.
	transition_->setText(shown.size() < 4 && shown != transitionText_ ? QString() : shown);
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
	progressTimer_->stop();
	renderer_ = nullptr;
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
