// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "ui/overlay-dock.hpp"
#include "controller/overlay-controller.hpp"
#include "ui/look.hpp"
#include "ui/template-editor.hpp"

#include <obs-module.h>

#include <QFileDialog>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QListWidget>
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
	auto *editor = look::iconButton(look::icon::editor, text("Dock.Editor.Tip"), QStringLiteral("E"));
	auto *import = look::iconButton(look::icon::importCsv, text("Dock.Import.Tip"), QStringLiteral("CSV"));
	auto *about = look::iconButton(look::icon::info, text("Dock.About.Tip"), QStringLiteral("i"));
	header->addWidget(dot_);
	header->addWidget(onAir_, 1);
	header->addWidget(countdown_);
	header->addWidget(editor);
	header->addWidget(import);
	header->addWidget(about);
	column->addLayout(header);

	ready_ = new ElidedLabel(this);
	ready_->setObjectName("muted");
	ready_->setTextFormat(Qt::PlainText);
	column->addWidget(ready_);

	rundown_ = new QListWidget(this);
	rundown_->setToolTip(text("Dock.Rundown.Tip"));
	rundown_->setUniformItemSizes(true);
	column->addWidget(rundown_, 1);

	// The director's commands: moving in the rundown on the left, what goes on air on the right.
	auto *commands = new QHBoxLayout;
	commands->setSpacing(6);
	previous_ = look::iconButton(look::icon::previous, text("Dock.Previous.Tip"), QStringLiteral("<"));
	next_ = look::iconButton(look::icon::next, text("Dock.Next.Tip"), QStringLiteral(">"));
	cue_ = look::iconButton(look::icon::cue, text("Dock.Cue.Tip"), QStringLiteral("A"));
	continue_ = look::iconButton(look::icon::continueStep, text("Dock.Continue.Tip"), QStringLiteral(">>"));
	clear_ = look::iconButton(look::icon::clear, text("Dock.Clear.Tip"), QStringLiteral("X"));
	take_ = new QPushButton(text("Dock.Take"), this);
	take_->setObjectName("take");
	take_->setToolTip(text("Dock.Take.Tip").arg(takeKeys().toString(QKeySequence::NativeText)));
	for (auto *button : {previous_, next_, cue_})
		commands->addWidget(button);
	commands->addStretch(1);
	for (auto *button : {continue_, clear_})
		commands->addWidget(button);
	commands->addWidget(take_);
	column->addLayout(commands);

	auto *shortcut = new QShortcut(takeKeys(), this);
	shortcut->setContext(Qt::WidgetWithChildrenShortcut);

	connect(previous_, &QPushButton::clicked, controller, &OverlayController::previous);
	connect(next_, &QPushButton::clicked, controller, &OverlayController::next);
	connect(cue_, &QPushButton::clicked, controller, &OverlayController::cue);
	connect(continue_, &QPushButton::clicked, controller, &OverlayController::continueStep);
	connect(clear_, &QPushButton::clicked, controller, &OverlayController::clear);
	connect(take_, &QPushButton::clicked, controller, &OverlayController::take);
	connect(shortcut, &QShortcut::activated, controller, &OverlayController::take);
	connect(import, &QPushButton::clicked, this, &OverlayDock::importCsv);
	connect(editor, &QPushButton::clicked, this, &OverlayDock::showEditor);
	connect(about, &QPushButton::clicked, this, &OverlayDock::showAbout);
	connect(rundown_, &QListWidget::currentRowChanged, this, [this](int row) {
		if (controller_ && row >= 0 && row != controller_->selected())
			controller_->select(row);
	});
	// A double click prepares the item, as Anteprima.
	connect(rundown_, &QListWidget::itemDoubleClicked, this, [this] {
		if (controller_)
			controller_->cue();
	});
	connect(controller, &OverlayController::stateChanged, this, &OverlayDock::refresh);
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
	if (remaining >= 0)
		countdown_->setText(QLocale().toString(remaining / 1000.0, 'f', 1) + QStringLiteral(" s"));
	static_cast<ElidedLabel *>(ready_)->setFullText(
		channel.hasReady() ? text("Dock.Ready").arg(titleOf(channel.readyItem())) : text("Dock.NothingReady"));

	const bool hasItems = !project.rundown.isEmpty();
	previous_->setEnabled(controller_->selected() > 0);
	next_->setEnabled(hasItems && controller_->selected() + 1 < project.rundown.size());
	cue_->setEnabled(hasItems);
	take_->setEnabled(channel.hasReady() || hasItems);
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

void OverlayDock::shutdown()
{
	delete editor_.data();
}

void OverlayDock::importCsv()
{
	if (!controller_)
		return;
	const QString path = QFileDialog::getOpenFileName(this, text("Import.Title"), QString(), text("Import.Filter"));
	if (path.isEmpty())
		return;
	QString error;
	if (!controller_->importCsv(path, &error))
		QMessageBox::warning(this, text("Import.Title"), text("Import.Failed").arg(path, error));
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
