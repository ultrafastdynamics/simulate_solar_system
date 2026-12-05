#include "qt_window.hpp"
#include "simulation/euler.hpp"
#include "simulation/rk4.hpp"
#include "qt_plotframe.hpp"
#include "qt_box.hpp"
#include "qt_object_box.hpp"
#include "object.hpp"
#include "qcustomplot.h"
#include "qscience_spin_box.hpp"
#include "ioparser.hpp"

#include <QGridLayout>
#include <QHeaderView>
#include <QScrollBar>
#include <QSplitter>
#include <QDataStream>
#include <QPersistentModelIndex>
#include <QSet>
#include <QSignalBlocker>
#include <QMessageBox>
#include <QDateTime>
#include <QFileDialog>
#include <QSaveFile>
#include <QToolBar>
#include <QAction>
#include <QApplication>
#include <QLibraryInfo>
#include <QLabel>
#include <QFrame>
#include <QString>
#include <QTextStream>
#include <QComboBox>
#include <QPushButton>
#include <QLayoutItem>
#include <QHBoxLayout>
#include <QCheckBox>
#include <QStringList>
#include <QTableWidgetItem>
#include <QStyledItemDelegate>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QShortcut>
#include <QStyle>
#include <QKeyEvent>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <iterator>
#include <limits>
#include <optional>
#include <set>

#define STR_EQUAL 0

namespace {
QPalette darkPalette(QPalette palette)
{
    const QColor text("#e8edf5");
    const QColor muted("#93a1b3");
    palette.setColor(QPalette::Window, QColor("#202733"));
    palette.setColor(QPalette::Base, QColor("#151b24"));
    palette.setColor(QPalette::AlternateBase, QColor("#283240"));
    palette.setColor(QPalette::Button, QColor("#343f50"));
    palette.setColor(QPalette::Light, QColor("#536174"));
    palette.setColor(QPalette::Midlight, QColor("#455266"));
    palette.setColor(QPalette::Mid, QColor("#394454"));
    palette.setColor(QPalette::Dark, QColor("#121821"));
    palette.setColor(QPalette::Shadow, QColor("#0b1017"));
    palette.setColor(QPalette::ToolTipBase, QColor("#343f50"));
    palette.setColor(QPalette::ToolTipText, text);
    palette.setColor(QPalette::Highlight, QColor("#315c88"));
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::Link, QColor("#99c9ff"));
    for(auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
    {
        palette.setColor(role, text);
        palette.setColor(QPalette::Disabled, role, muted);
    }
    return palette;
}

QString configLabel(const QString& filename)
{
    struct ConfigLabel { const char* filename; const char* label; };
    static const ConfigLabel builtins[] = {
        {"four_suns", QT_TRANSLATE_NOOP("Configurations", "Four suns")},
        {"light_heavy", QT_TRANSLATE_NOOP("Configurations", "Light and heavy bodies")},
        {"solar_system", QT_TRANSLATE_NOOP("Configurations", "Solar system")},
        {"solar_system_disturbed", QT_TRANSLATE_NOOP("Configurations", "Disturbed solar system")},
        {"sun_catches_planet", QT_TRANSLATE_NOOP("Configurations", "Sun captures a planet")},
        {"sun_earth", QT_TRANSLATE_NOOP("Configurations", "Sun and Earth")},
        {"sun_earth_moon", QT_TRANSLATE_NOOP("Configurations", "Sun, Earth and Moon")},
        {"system_three_suns", QT_TRANSLATE_NOOP("Configurations", "System with three suns")},
        {"three_body", QT_TRANSLATE_NOOP("Configurations", "Three-body system")},
        {"two_suns", QT_TRANSLATE_NOOP("Configurations", "Two suns")},
    };
    for(const auto& entry : builtins)
        if(filename == QLatin1String(entry.filename))
            return QCoreApplication::translate("Configurations", entry.label);
    return filename;
}

QString windowStyle(bool dark)
{
    return QStringLiteral(
        "QLabel[sectionHeading=\"true\"] { font-weight: bold; color: %1; }"
        "QToolBar QLabel, QToolBar QToolButton:enabled { font-weight: bold; color: %2; }"
        "QTObjectArea, QScrollArea#velocities, QScrollArea#velocities QWidget { background: %3; }")
        .arg(dark ? "palette(link)" : "#113680",
             dark ? "palette(window-text)" : "#8b0a0a",
             dark ? "palette(base)" : "white");
}

double tableNumber(const QString& text, QLocale locale, bool& ok)
{
    locale.setNumberOptions(QLocale::OmitGroupSeparator | QLocale::RejectGroupSeparator);
    const double value = locale.toDouble(text, &ok);
    return ok ? value : text.toDouble(&ok); // also accept pasted numbers using a decimal point
}

QLineEdit* bodyNumberEditor(QWidget* parent, double limit)
{
    auto* edit = new QLineEdit(parent);
    edit->setValidator(new BodyNumberInput(-limit, limit, edit));
    return edit;
}

class BodyNameDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QString displayText(const QVariant& value, const QLocale&) const override
    {
        return QTObjectBox::displayName(value.toString());
    }

    void setEditorData(QWidget* editor, const QModelIndex& index) const override
    {
        auto* edit = static_cast<QLineEdit*>(editor);
        edit->setText(QTObjectBox::displayName(index.data(Qt::EditRole).toString()));
        edit->selectAll();
    }

    void setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const override
    {
        auto* edit = static_cast<QLineEdit*>(editor);
        if(edit->isModified())
            model->setData(index, QTObjectBox::presetName(edit->text()));
    }
};

class MassDelegate : public QStyledItemDelegate
{
public:
    MassDelegate(BodyNumberInput* input, QObject* parent) : QStyledItemDelegate(parent), input_(input) {}

    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&, const QModelIndex& index) const override
    {
        if(input_->bottom() == 0. && index.data(Qt::UserRole).toDouble() < 0.)
            return nullptr;

        auto* edit = new QLineEdit(parent);
        edit->setValidator(input_);
        return edit;
    }

    void setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const override
    {
        auto* edit = static_cast<QLineEdit*>(editor);
        if(!edit->isModified() || !edit->hasAcceptableInput())
            return;

        const double mass = input_->boundedValue(edit->text());
        model->setData(index, input_->locale().toString(mass, 'g', QLocale::FloatingPointShortest));
    }

private:
    BodyNumberInput* input_;
};

class MotionDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QString displayText(const QVariant& value, const QLocale& locale) const override
    {
        bool ok;
        const double number = value.toDouble(&ok);
        return ok ? locale.toString(number, 'e', BodyNumberInput::decimalsShown) : value.toString();
    }

    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&, const QModelIndex& index) const override
    {
        const double limit = index.column() <= 3 ? BodyNumberInput::positionLimit : BodyNumberInput::velocityLimit;
        return bodyNumberEditor(parent, limit);
    }

    void setEditorData(QWidget* editor, const QModelIndex& index) const override
    {
        auto* edit = static_cast<QLineEdit*>(editor);
        edit->setText(displayText(index.data(Qt::EditRole), edit->locale()));
        edit->selectAll();
    }

    void setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const override
    {
        auto* edit = static_cast<QLineEdit*>(editor);
        if(!edit->isModified() || !edit->hasAcceptableInput())
            return;

        const auto* input = static_cast<const BodyNumberInput*>(edit->validator());
        const QString number = input->boundedMotionText(edit->text());
        const double original = index.data(Qt::EditRole).toDouble();
        // Qt 5 table items compare doubles approximately. Store the edited digits so a
        // value that previously rounded to the limit can still be set to the exact limit.
        if(std::abs(number.toDouble()) == input->maximum() ||
           number != QString::number(original, 'e', BodyNumberInput::decimalsShown))
            model->setData(index, number);
    }
};

class AdaptiveDecimalSpinBox : public MyDoubleSpinBox
{
#if QT_VERSION >= QT_VERSION_CHECK(5, 12, 0)
public:
    AdaptiveDecimalSpinBox()
    {
        setStepType(QAbstractSpinBox::AdaptiveDecimalStepType);
    }
#else
protected:
    void stepBy(int steps) override
    {
        const double scale = std::pow(10., decimals());
        qint64 units = qRound64(value() * scale);
        if(steps < 0)
            --units;   // Use the smaller increment when stepping down at a power of ten.

        qint64 step = 1;
        while(units >= 100)
        {
            units /= 10;
            step *= 10;
        }
        setSingleStep(step / scale);
        QDoubleSpinBox::stepBy(steps);
    }
#endif

protected:
    bool event(QEvent* event) override
    {
        if(event->type() == QEvent::ShortcutOverride)
        {
            auto* key = static_cast<QKeyEvent*>(event);
            if(key->modifiers() == Qt::NoModifier &&
               (key->key() == Qt::Key_Up || key->key() == Qt::Key_Down))
            {
                key->accept();
                return true;
            }
        }
        return MyDoubleSpinBox::event(event);
    }
};
}

/***************************************
 * QTWindow
 ***************************************/
QTWindow::QTWindow(QWidget *parent)
    : QMainWindow(parent), central_widget_(new QTCentralWidget()),
      light_palette_(qApp->palette()), light_stylesheet_(qApp->styleSheet())
{
    toolbar_ = addToolBar(QString());
    toolbar_->setFloatable(false);
    toolbar_->setMovable(false);
    restore_defaults_ = toolbar_->addAction(QString());
    connect(restore_defaults_, &QAction::triggered, this, &QTWindow::confirmRestoreDefaults);
    dark_mode_ = toolbar_->addAction(QString());
    dark_mode_->setCheckable(true);
    dark_mode_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_D));
    dark_mode_->setAutoRepeat(false);
    connect(dark_mode_, &QAction::toggled, this, &QTWindow::setDarkMode);
    language_ = toolbar_->addAction(QString());
    connect(language_, &QAction::triggered, this, [this]() {
        setGerman(!german_);
    });
    full_screen_ = toolbar_->addAction(QString());
    full_screen_->setCheckable(true);
    full_screen_->setShortcut(QKeySequence(Qt::Key_F11));
    full_screen_->setAutoRepeat(false);
    connect(full_screen_, &QAction::triggered, this, [this]() {
        setWindowState(windowState() ^ Qt::WindowFullScreen);
    });
    screenshot_ = toolbar_->addAction(QString());
    screenshot_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_P));
    screenshot_->setAutoRepeat(false);
    connect(screenshot_, &QAction::triggered, this, &QTWindow::savePlotScreenshot);
    QWidget* empty = new QWidget();
    empty->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
    toolbar_->addWidget(empty);
    start_ = toolbar_->addAction(QString());
    back_to_latest_ = toolbar_->addAction(QString());
    back_to_latest_->setVisible(false);
    connect(back_to_latest_, &QAction::triggered, central_widget_, &QTCentralWidget::backToLatest);
    toolbar_->addSeparator();
    reset_simulation_ = toolbar_->addAction(QString());
    reset_simulation_->setEnabled(false);
    toolbar_->addSeparator();
    speed_label_ = new QLabel();
    toolbar_->addWidget(speed_label_);
    toolbar_->addWidget(central_widget_->getDaysPerUpdateBox());

    QShortcut* show_save = new QShortcut(QKeySequence(Qt::CTRL + Qt::Key_S), this);
    connect(show_save, &QShortcut::activated, central_widget_, &QTCentralWidget::toggleSave);
    QShortcut* toggle_grid = new QShortcut(QKeySequence(Qt::CTRL + Qt::Key_G), this);
    connect(toggle_grid, &QShortcut::activated, central_widget_, &QTCentralWidget::toggleGrid);
    short_pause_ = new QShortcut(Qt::Key_Space, this);
    connect(short_pause_, &QShortcut::activated, this, &QTWindow::onStartPause);

    // connect(start_, &QAction::triggered, central_widget_, &QTCentralWidget::run);
    connect(start_, &QAction::triggered, this, &QTWindow::onStartPause);
    connect(central_widget_->plotframe_, &QTPlotframe::historyScrolled, this, [this]() {
        if(sim_active_)
        {
            if(!is_paused_)
                central_widget_->stop();
            is_paused_ = true;
            central_widget_->showPausedFrame(); // The plot draws the newly selected frame.
        }
        updateStartButton();
    });
    connect(central_widget_, &QTCentralWidget::bodyEditsChanged, this, &QTWindow::updateStartButton);
    connect(central_widget_, &QTCentralWidget::simulationAborted, this, [this]() {
        sim_active_ = false;
        is_paused_ = false;
        updateStartButton();
    });
    connect(reset_simulation_, &QAction::triggered, central_widget_, &QTCentralWidget::resetSimulation);

    setCentralWidget(central_widget_);
    dark_mode_->setChecked(true);
    central_widget_->setFocus();

    retranslateUi();
    //resize(1040, 585);
    showMaximized();
}

QTWindow::~QTWindow()
{
    delete central_widget_;
}

void QTWindow::setGerman(bool enabled)
{
    if(enabled == german_)
        return;
    if(enabled)
    {
        if(!german_text_.load(":/i18n/kepler_de.qm"))
            return;
        if(qt_german_text_.load("qtbase_de", QLibraryInfo::location(QLibraryInfo::TranslationsPath)))
            qApp->installTranslator(&qt_german_text_);
        german_ = true;
        qApp->installTranslator(&german_text_);
    }
    else
    {
        german_ = false;
        qApp->removeTranslator(&german_text_);
        qApp->removeTranslator(&qt_german_text_);
    }
    emit languageChanged(german_);
}

void QTWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    if(event->type() == QEvent::LanguageChange)
        retranslateUi();
    else if(event->type() == QEvent::WindowStateChange)
        full_screen_->setChecked(isFullScreen());
}

void QTWindow::keyPressEvent(QKeyEvent* event)
{
    if(isFullScreen() && event->key() == Qt::Key_Escape && event->modifiers() == Qt::NoModifier)
    {
        setWindowState(windowState() & ~Qt::WindowFullScreen);
        event->accept();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

void QTWindow::retranslateUi()
{
    setWindowTitle(tr("Physics in Space – Rethfeld Group, RPTU University Kaiserslautern-Landau"));
    toolbar_->setWindowTitle(tr("Main toolbar"));
    restore_defaults_->setText(tr("Restore defaults"));
    dark_mode_->setText(tr("Dark mode"));
    full_screen_->setText(tr("Full screen"));
    full_screen_->setToolTip(tr("Toggle full screen (F11). Press Esc to exit."));
    screenshot_->setText(tr("Screenshot"));
    screenshot_->setToolTip(tr("Save the current plot as a PNG (%1)").arg(screenshot_->shortcut().toString(QKeySequence::NativeText)));
    language_->setText(german_ ? QStringLiteral("English") : QStringLiteral("Deutsch"));
    language_->setToolTip(tr("Change language"));
    reset_simulation_->setText(tr("Reset simulation"));
    reset_simulation_->setToolTip(tr("Pause at day 0 with each remaining object at its starting position and velocity"));
    back_to_latest_->setText(tr("Back to latest"));
    back_to_latest_->setToolTip(tr("Discard pending edits and show the latest calculated frame"));
    speed_label_->setText(tr("Simulation speed:"));
    updateStartButton();
}

void QTWindow::savePlotScreenshot()
{
    // Capture before the file dialog opens, while the selected frame is still on screen.
    const QPixmap frame = central_widget_->plotframe_->getPlot()->grab();
    QFileDialog dialog(this, tr("Save plot screenshot"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setNameFilter(tr("PNG image (*.png)"));
    dialog.setDefaultSuffix(QStringLiteral("png"));
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    dialog.selectFile(QStringLiteral("kepler-%1.png").arg(stamp));
    if(dialog.exec() != QDialog::Accepted)
        return;

    QSaveFile file(dialog.selectedFiles().first());
    if(!file.open(QIODevice::WriteOnly) || !frame.save(&file, "PNG") || !file.commit())
        QMessageBox::warning(this, dialog.windowTitle(), tr("Could not save the image to %1.").arg(file.fileName()));
}

void QTWindow::confirmRestoreDefaults()
{
    QMessageBox dialog(QMessageBox::Question, tr("Restore defaults"),
                       tr("Replace the current setup and simulation settings with the Sun–Earth defaults?"),
                       QMessageBox::NoButton, this);
    if(sim_active_)
        dialog.setInformativeText(tr("The current run and its history will be discarded."));

    auto* restore = dialog.addButton(tr("Restore defaults"), QMessageBox::DestructiveRole);
    auto* cancel = dialog.addButton(tr("Cancel"), QMessageBox::RejectRole);
    dialog.setDefaultButton(cancel);
    dialog.setEscapeButton(cancel);
    dialog.exec();
    if(dialog.clickedButton() == restore)
        central_widget_->resetSettings();
}

void QTWindow::onStartPause()
{
    if(sim_active_)
    {
        togglePause();
    }
    else
    {
        run();
    }
}

void QTWindow::run()
{
    central_widget_->run();
    sim_active_ = true;
    is_paused_ = false;
    updateStartButton();
}

void QTWindow::togglePause()
{
    if(is_paused_ && !central_widget_->finishBodyEdit())
        return;
    is_paused_ = !is_paused_;
    central_widget_->togglePause(is_paused_);
    updateStartButton();
}

void QTWindow::updateStartButton()
{
    if(!sim_active_)
    {
        start_->setText(tr("Start"));
    }
    else
    {
        start_->setText(is_paused_ ? tr("Continue") : tr("Pause"));
    }
    reset_simulation_->setEnabled(sim_active_);
    const auto& history = central_widget_->plotframe_->history();
    const bool editing = sim_active_ && is_paused_;
    const bool branching = editing && (history.inPast() || history.hasEdits() || central_widget_->incompleteBodyEdit());
    back_to_latest_->setVisible(branching);
    if(editing && history.inPast())
        start_->setToolTip(tr("Continue from this frame and replace later history"));
    else if(editing && history.hasEdits())
        start_->setToolTip(tr("Apply the body edits and continue"));
    else
        start_->setToolTip(start_->text());
}

void QTWindow::setDarkMode(bool enabled)
{
    // Ubuntu.qss supplies light colors and wraps the underlying widget style.
    qApp->setStyleSheet(QString());
    const QString currentStyle = qApp->style()->objectName();
    if(light_style_name_.isEmpty())
        light_style_name_ = currentStyle;

    // Fusion honors the dark palette on every platform. Set the style before the colors.
    const QString targetStyle = enabled ? QStringLiteral("Fusion") : light_style_name_;
    if(currentStyle.compare(targetStyle, Qt::CaseInsensitive) != 0)
        QApplication::setStyle(targetStyle);
    qApp->setPalette(enabled ? darkPalette(light_palette_) : light_palette_);
    if(!enabled)
        qApp->setStyleSheet(light_stylesheet_);
    setStyleSheet(windowStyle(enabled));
    central_widget_->plotframe_->useDarkmode(enabled);
}

/***************************************
 * QTCentralWidget
 ***************************************/
struct QTCentralWidget::ObjectEdit
{
    QByteArray table;
    // An unfinished row can leave the plot displaying an earlier, valid draft.
    std::optional<std::vector<BodyRow>> preview;
    std::optional<BodyHistory::SavedFrame> before_drag;
};

QTCentralWidget::QTCentralWidget(QWidget *parent)
    : QWidget(parent), plot_update_timer_(new QTimer(this))
{

    auto* undo = new QShortcut(QKeySequence::Undo, this);
    connect(undo, &QShortcut::activated, this, &QTCentralWidget::undoObjectEdit);
    connect(plot_update_timer_, SIGNAL(timeout()), this, SLOT(updatePlot()));

    //Settings Frame
    auto *frame1 = new QFrame(this);
    frame1->setFrameStyle(QFrame::Box); //could be removed

    numerics_label_ = new QLabel(frame1);
    numerics_label_->setProperty("sectionHeading", true);

    timestep_label_ = new QLabel(frame1);

    timestep_box_ = new AdaptiveDecimalSpinBox();
    timestep_box_->setMaximum(99999999);
    timestep_box_->setMinimum(0.0001);
    timestep_box_->setDecimals(4);
    timestep_box_->setKeyboardTracking(false);
    timestep_box_->setFixedWidth(200);

    days_per_update_box_ = new AdaptiveDecimalSpinBox();
    days_per_update_box_->setMaximum(999);
    days_per_update_box_->setMinimum(0.1);
    days_per_update_box_->setDecimals(1);
    days_per_update_box_->setValue(35);
    days_per_update_box_->setFixedWidth(65);

    sim_label_ = new QLabel(frame1);

    sim_checkbox_ = new QComboBox(frame1);
    sim_checkbox_->addItem("Euler");
    sim_checkbox_->addItem("RK4");
    sim_checkbox_->setCurrentText("RK4");


    QFrame* line2 = new QFrame();
    line2->setGeometry(QRect(/* ... */));
    line2->setFrameShape(QFrame::HLine);
    line2->setFrameShadow(QFrame::Sunken);
    

    feature_label_ = new QLabel(frame1);
    feature_label_->setProperty("sectionHeading", true);

    reset_view_ = new QPushButton(frame1);
    connect(reset_view_, &QPushButton::clicked, this, &QTCentralWidget::resetView);

    history_checkbox_line_ = new QCheckBox(frame1);
    history_checkbox_line_->setChecked(true);

    follow_label_ = new QLabel(frame1);
    follow_box_ = new QComboBox(frame1);
    follow_box_->addItem(QString());

    QFrame* line5 = new QFrame();
    line5->setGeometry(QRect(/* ... */));
    line5->setFrameShape(QFrame::HLine);
    line5->setFrameShadow(QFrame::Sunken);
    

    obj_label_ = new QLabel(frame1);
    obj_label_->setProperty("sectionHeading", true);

    config_label_ = new QLabel(frame1);
    std::string path = std::string(__FILE__).substr(0, std::string(__FILE__).find_last_of("/")) + "/../config";
    std::vector<std::string> files = IOParser::getFilesInDirectory(path);
    config_load_ = new QComboBox(frame1);
    config_load_->setFocusPolicy( Qt::StrongFocus );
    for (auto& file : files) {
        const auto key = QString::fromStdString(file);
        config_load_->addItem(configLabel(key), key);
    }
    config_load_->setCurrentIndex(config_load_->findData("sun_earth"));
    resetTimestepForConfig();
    connect(config_load_, QOverload<int>::of(&QComboBox::activated), this, &QTCentralWidget::loadConfig);

    load_button_ = new QPushButton(frame1); //to prevent jumping of the save button
    load_button_->setMinimumWidth(40);
    load_button_->setMaximumWidth(80);
    load_button_->setVisible(false);
    QSizePolicy sp_retain = load_button_->sizePolicy();
    sp_retain.setRetainSizeWhenHidden(true);
    load_button_->setSizePolicy(sp_retain);

    save_label_ = new QLabel(frame1);
    save_label_->setVisible(false);
    save_name_ = new QLineEdit(frame1);
    save_name_->setMaxLength(30);
    save_name_->setFixedWidth(200);
    save_name_->setVisible(false);

    save_button_ = new QPushButton(frame1);
    save_button_->setMinimumWidth(40);
    save_button_->setMaximumWidth(80);
    save_button_->setVisible(false);
    connect(save_button_, &QPushButton::clicked, this, &QTCentralWidget::saveConfig);

    object_hint_ = new QLabel(frame1);
    object_hint_->setWordWrap(true);

    object_area_ = new QTObjectArea(frame1);
    auto* unlock = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N), this);
    unlock->setAutoRepeat(false);
    connect(unlock, &QShortcut::activated, object_area_, &QTObjectArea::unlockNegativeMasses);
    //QFrame* line4 = new QFrame();
    //line4->setGeometry(QRect(/* ... */));
    //line4->setFrameShape(QFrame::HLine);
    //line4->setFrameShadow(QFrame::Sunken);

    vel_label_ = new QLabel(frame1);
    vel_label_->setProperty("sectionHeading", true);
    vel_label_->setWordWrap(true);

    QScrollArea* vel_box = new QScrollArea(frame1);
    vel_box->setObjectName("velocities");
    auto* vel_frame_ = new QFrame(frame1);
    vel_grid_ = new QGridLayout(vel_frame_);
    vel_box->setWidget(vel_frame_);
    vel_box->setWidgetResizable(true);

    auto *left_grid_ = new QGridLayout(frame1);
    // left_grid_->setHorizontalSpacing(0);

    uint i=0;
    left_grid_->addWidget(numerics_label_, i++, 0, 1, 2);
    left_grid_->addWidget(timestep_label_, i, 0, 1, 1);
    left_grid_->addWidget(timestep_box_, i++, 1, 1,  1);
    left_grid_->addWidget(sim_label_, i, 0, 1, 1);
    left_grid_->addWidget(sim_checkbox_, i++, 1, 1, 1);
    left_grid_->addWidget(line2, i++, 0, 1, 5);
    left_grid_->addWidget(feature_label_, i, 0, 1, 1);
    left_grid_->addWidget(reset_view_, i++, 1, 1, 1, Qt::AlignRight);
    left_grid_->addWidget(history_checkbox_line_, i++, 1, 1, 1);
    left_grid_->addWidget(follow_label_, i, 0, 1, 1);
    left_grid_->addWidget(follow_box_, i++, 1, 1, 1);
    left_grid_->addWidget(line5, i++, 0, 1, 5);
    left_grid_->addWidget(obj_label_, i++, 0, 1, 1);
    left_grid_->addWidget(config_label_, i, 0, 1, 1);
    left_grid_->addWidget(config_load_, i, 1, 1, 1);
    left_grid_->addWidget(load_button_, i++, 2, 1, 1);
    left_grid_->addWidget(save_label_, i, 0, 1, 1);
    left_grid_->addWidget(save_name_, i, 1, 1, 1);
    left_grid_->addWidget(save_button_, i++, 2, 1, 1);
    left_grid_->addWidget(object_hint_, i++, 0, 1, 5);
    left_grid_->addWidget(object_area_, i++, 0, 1, 5);
    //left_grid_->addWidget(line4, i++, 0, 1, 2);
    left_grid_->addWidget(vel_label_, i++, 0, 1, 5);
    left_grid_->addWidget(vel_box, i++, 0, 1, 5);

    //Plot Frame
    plotframe_ = new QTPlotframe(this);
    connect(plotframe_, &QTPlotframe::historyScrollRequested, object_area_, &QTObjectArea::finishCellEdit);
    connect(plotframe_, &QTPlotframe::beforeBodyPick, this, [this]() {
        if(simulation_ && !object_area_->isPaused())
            return;
        object_area_->finishCellEdit();
        if(!simulation_ && preview_timer_->isActive())
        {
            preview_timer_->stop();
            showPreview();
        }
    });
    connect(plotframe_, &QTPlotframe::bodyDropped, this, [this](int number, const QPointF& position) {
        auto before = plotframe_->history().saveFrame();
        if(simulation_ && !object_area_->isPaused())
        {
            plotframe_->stagePlaybackMove(number, position);
            proceed();
            drag_undo_.push_back(std::move(before));
            object_area_->updateReadouts(simulation_->getObjects());
            return;
        }
        const auto edits = object_edits_.size();
        if(!object_area_->moveBody(number, position))
            return;
        if(!simulation_)
        {
            preview_timer_->stop();
            resetSetupHistory(true);
        }
        recordObjectEdit();
        if(object_edits_.size() > edits)
            object_edits_.back().before_drag = std::move(before);
    });
    connect(plotframe_, &QTPlotframe::bodiesChanged, this, &QTCentralWidget::updateBodyControls);
    connect(follow_box_, QOverload<int>::of(&QComboBox::activated), this, [this](int row) {
        plotframe_->setFollowIndex(row - 1);
    });
    auto *plot = plotframe_->getPlot();

    auto* right_grid_ = new QGridLayout(plotframe_);
    right_grid_->addWidget(plot, 0, 0, 1, 1);

    auto* frame_grid = new QGridLayout(this);
    auto* splitter = new QSplitter(this);
    splitter->addWidget(frame1);
    splitter->addWidget(plotframe_);
    splitter->setStretchFactor(1, 1); // Give the plot any width beyond the controls' size hint.
    frame_grid->addWidget(splitter, 0, 0, 1, 1);
    //frame_grid->addWidget(frame1, 0, 0, 1, 7);
    //frame_grid->addWidget(plotframe_, 0, 7, 1, 8);
    setLayout(frame_grid);

    preview_timer_ = new QTimer(this);
    preview_timer_->setSingleShot(true);
    connect(preview_timer_, &QTimer::timeout, this, &QTCentralWidget::showPreview);
    connect(object_area_, &QTObjectArea::objectsChanged, this, &QTCentralWidget::onObjectsChanged);
    connect(object_area_, &QTObjectArea::frameEdited, this, &QTCentralWidget::stageBodyEdits);
    connect(object_area_, &QTObjectArea::editFinished, this, &QTCentralWidget::recordObjectEdit);
    connect(object_area_, &QTObjectArea::addFrameBodyRequested, this, [this]() {
        object_area_->addFrameRow(plotframe_->newBodyNumber());
    });
    preview_timer_->start(0);   // Vorschau schon für die Startkonfiguration
    connect(timestep_box_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double days) {
        if(simulation_)
        {
            simulation_->setTimestepInDays(days);
        }
    });
    connect(sim_checkbox_, &QComboBox::currentTextChanged, this, [this]() {
        if(!simulation_)
            return;

        // The displayed frame can be in the past. Only Continue commits a rewind.
        const auto state = simulation_->getState();
        createSolver(simulation_->getObjects());
        simulation_->restoreState(state);
    });
    retranslateUi();
    resetObjectUndo();
    qApp->installEventFilter(this);
}

QTCentralWidget::~QTCentralWidget()
{
    qApp->removeEventFilter(this);
}

void QTCentralWidget::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if(event->type() == QEvent::LanguageChange)
        retranslateUi();
}

void QTCentralWidget::retranslateUi()
{
    numerics_label_->setText(tr("Numerics:"));
    timestep_label_->setText(tr("Timestep (in days):"));
    sim_label_->setText(tr("Solver:"));
    feature_label_->setText(tr("Graphical settings:"));
    follow_label_->setText(tr("Follow object:"));
    obj_label_->setText(tr("Objects:"));
    config_label_->setText(tr("Load configuration:"));
    vel_label_->setText(tr("Velocities (time in days, v in m/s, v_x in blue, v_y in red):"));
    save_label_->setText(tr("Save configuration:"));
    reset_view_->setText(tr("Reset view"));
    load_button_->setText(tr("Load"));
    save_button_->setText(tr("Save"));
    history_checkbox_line_->setText(tr("Show object trajectories"));
    reset_view_->setToolTip(tr("Stop following and restore the starting zoom and center"));
    for(int i = 0; i < config_load_->count(); ++i)
        config_load_->setItemText(i, configLabel(config_load_->itemData(i).toString()));
    updateBodyLabels();
    updateObjectHint();
}

bool QTCentralWidget::eventFilter(QObject *obj, QEvent *e)
{
    if(e->type() == QEvent::Wheel && obj == config_load_ && !config_load_->hasFocus())
        return true;

    // Object editors normally claim Ctrl+Z for their private text buffers.
    // Let the window shortcut handle a whole object edit even with a cell focused.
    if(e->type() == QEvent::ShortcutOverride && static_cast<QKeyEvent*>(e)->matches(QKeySequence::Undo))
    {
        auto* widget = qobject_cast<QWidget*>(obj);
        if(widget && (widget == object_area_ || object_area_->isAncestorOf(widget)))
        {
            e->ignore();
            return true;
        }
    }

    return false;
}

void QTCentralWidget::updateBodyControls()
{
    while(auto* item = vel_grid_->takeAt(0))
    {
        item->widget()->hide();
        item->widget()->deleteLater();
        delete item;
    }
    const QSignalBlocker blocker(follow_box_);
    follow_box_->clear();
    follow_box_->addItem(QString());
    const auto& plots = plotframe_->getVelocityPlots();
    for(size_t i = 0; i < plots.size(); ++i)
    {
        follow_box_->addItem(QString());
        vel_grid_->addWidget(new QLabel(), 2*i, 0);
        vel_grid_->addWidget(plots[i], 2*i + 1, 0);
    }
    updateBodyLabels();
    follow_box_->setCurrentIndex(plotframe_->followIndex() + 1);
    plotframe_->showTrajectoryLines(history_checkbox_line_->isChecked());
}

void QTCentralWidget::updateBodyLabels()
{
    follow_box_->setItemText(0, tr("Don't follow"));
    const auto& names = plotframe_->getNames();
    for(size_t i = 0; i < names.size(); ++i)
    {
        const auto name = QTObjectBox::displayName(QString::fromStdString(names[i]));
        follow_box_->setItemText(i + 1, name);
        auto* label = static_cast<QLabel*>(vel_grid_->itemAtPosition(2*i, 0)->widget());
        label->setText(name + ":");
    }
}

void QTCentralWidget::toggleSave()
{
    if(save_label_->isVisible())
    {
        save_label_->setVisible(false);
        save_name_->setVisible(false);
        save_button_->setVisible(false);
    }
    else
    {
        save_label_->setVisible(true);
        save_name_->setVisible(true);
        save_button_->setVisible(true);
    }
}

void QTCentralWidget::toggleGrid(){
    plotframe_->toggleGrid();
}

QDoubleSpinBox* QTCentralWidget::getDaysPerUpdateBox()
{
    return days_per_update_box_;
}

void QTCentralWidget::run()
{
    object_area_->finishCellEdit();
    plotframe_->cancelBodyDrag();
    incomplete_edit_ = false;
    createSolver(resetSetupHistory(/*keep_view=*/true));
    object_area_->showFrame(plotframe_->history(), false);
    drag_undo_.clear();
    commitDragUndo();
    updateObjectHint();
    object_refresh_.start();
    plot_update_timer_->start(ms_per_update_);
}

void QTCentralWidget::updatePlot()
{
    if(plotframe_->isDraggingBody())
        return;
    simulation_->setDaysBetweenSaves(days_per_update_box_->value()*ms_per_update_/1000.);
    simulation_->runTillNextSave();
    plotframe_->update(simulation_->getState(), simulation_->getTrajectory());
    plotframe_->showTrajectoryLines(history_checkbox_line_->isChecked());
    if(object_refresh_.elapsed() >= 200)
    {
        object_area_->updateReadouts(simulation_->getObjects());
        object_refresh_.restart();
    }
    updateTimer();
}

void QTCentralWidget::stop()
{
    if(plot_update_timer_)
    {
        plot_update_timer_->stop();
    }
}

void QTCentralWidget::proceed()
{
    plotframe_->cancelBodyDrag();
    commitDragUndo();
    if(plotframe_->resumeFromCurrentFrame())
        restartSolverFromHistory();
    if(plot_update_timer_)
    {
        plot_update_timer_->start(ms_per_update_);
    }
}

void QTCentralWidget::restartSolverFromHistory()
{
    const auto& history = plotframe_->history();
    createSolver(history.objects());
    simulation_->resumeAt(history.seconds(), history.sweptArea());
}

void QTCentralWidget::commitDragUndo()
{
    // Continuing from the past discards the later branch and its undo points.
    const int frame = plotframe_->history().index();
    while(!drag_undo_.empty() && drag_undo_.back().index > frame)
        drag_undo_.pop_back();
    for(auto& edit : object_edits_)
        if(edit.before_drag)
            drag_undo_.push_back(std::move(*edit.before_drag));
    object_edits_.clear();
}

void QTCentralWidget::togglePause(bool is_paused)
{
    if(is_paused)
    {
        stop();
        plotframe_->showFullHistory();
        showPausedFrame();
    }
    else
    {
        proceed();
        object_area_->showFrame(plotframe_->history(), false);
        updateObjectHint();
        object_refresh_.start();
    }
}

void QTCentralWidget::showPausedFrame()
{
    plotframe_->cancelBodyDrag();
    const auto& history = plotframe_->history();
    object_area_->showFrame(history, true);
    // Reset can bring together bodies that originally shared a name.
    const bool renamed = history.hasEdits() && object_area_->numberDuplicateNames();
    std::vector<BodyRow> rows;
    incomplete_edit_ = history.hasEdits() && !object_area_->readFrame(rows).isEmpty();
    if(renamed && !incomplete_edit_)
        plotframe_->stageRows(rows);
    plotframe_->setIncompleteRow(incomplete_edit_);
    resetObjectUndo();
    updateObjectHint();
}

void QTCentralWidget::updateObjectHint()
{
    if(!simulation_)
        object_hint_->setText(tr("Starting values"));
    else if(!object_area_->isPaused())
        object_hint_->setText(tr("Drag a body on the plot to move it. Pause to edit the table."));
    else if(incomplete_edit_)
    {
        std::vector<BodyRow> rows;
        object_hint_->setText(object_area_->readFrame(rows));
    }
    else if(plotframe_->history().hasEdits())
        object_hint_->setText(tr("Continue applies these edits. Back to latest discards them."));
    else
        object_hint_->setText(tr("Double-click a value to edit. Use '+' or '×' to add or remove a body."));
}

void QTCentralWidget::stageBodyEdits()
{
    std::vector<BodyRow> rows;
    const auto error = object_area_->readFrame(rows);
    incomplete_edit_ = !error.isEmpty();
    plotframe_->setIncompleteRow(incomplete_edit_);
    if(incomplete_edit_)
        object_hint_->setText(error);
    else
    {
        plotframe_->stageRows(rows);
        updateObjectHint();
    }
    emit bodyEditsChanged();
}

void QTCentralWidget::recordObjectEdit()
{
    if(simulation_ && !object_area_->isPaused())
        return;
    auto table = object_area_->editState();
    if(!object_edits_.empty() && table == object_edits_.back().table)
        return;

    ObjectEdit edit{std::move(table), {}, {}};
    if(incomplete_edit_)
    {
        const auto& history = plotframe_->history();
        const auto objects = history.objects();
        edit.preview.emplace();
        for(size_t i = 0; i < objects.size(); ++i)
            edit.preview->push_back({history.roster()->at(i)->number, objects[i]});
    }
    object_edits_.push_back(std::move(edit));
}

void QTCentralWidget::resetObjectUndo()
{
    object_edits_.clear();
    recordObjectEdit();
}

void QTCentralWidget::undoCommittedDrag()
{
    if(!simulation_ || incomplete_edit_ || plotframe_->history().hasEdits())
        return;
    const int frame = plotframe_->history().index();
    auto undo = std::find_if(drag_undo_.rbegin(), drag_undo_.rend(),
                             [frame](const auto& saved) { return saved.index <= frame; });
    if(undo == drag_undo_.rend())
        return;
    plotframe_->restoreFrame(*undo);
    drag_undo_.erase(std::prev(undo.base()), drag_undo_.end());
    restartSolverFromHistory();
    if(object_area_->isPaused())
        showPausedFrame();
    else
        object_area_->showFrame(plotframe_->history(), false);
    emit bodyEditsChanged();
}

void QTCentralWidget::undoObjectEdit()
{
    if(plotframe_->isDraggingBody())
    {
        plotframe_->cancelBodyDrag();
        return;
    }
    if(!simulation_ || object_area_->isPaused())
        object_area_->finishCellEdit();
    if(object_edits_.size() < 2)
    {
        undoCommittedDrag();
        return;
    }
    object_edits_.pop_back();
    const auto& previous = object_edits_.back();
    plotframe_->cancelBodyDrag();
    object_area_->restoreEditState(previous.table);
    if(simulation_)
    {
        if(previous.preview)
            plotframe_->stageRows(*previous.preview);
        stageBodyEdits();
    }
    else
    {
        preview_timer_->stop();
        // Setup undo restores cell values by row, so a row may now describe a different body.
        plotframe_->setFollowIndex(-1);
        resetSetupHistory(/*keep_view=*/true);
    }
}

bool QTCentralWidget::finishBodyEdit()
{
    object_area_->finishCellEdit();
    return !incomplete_edit_;
}

void QTCentralWidget::backToLatest()
{
    object_area_->finishCellEdit();
    plotframe_->showLatest();
}

void QTCentralWidget::resetSimulation()
{
    object_area_->finishCellEdit();
    plotframe_->rewindToStart();
}

void QTCentralWidget::resetView()
{
    follow_box_->setCurrentIndex(0);
    plotframe_->setFollowIndex(-1);
    plotframe_->resetView();
}

void QTCentralWidget::resetSettings()
{
    onObjectsChanged();
    days_per_update_box_->setValue(35.);
    sim_checkbox_->setCurrentText("RK4");
    config_load_->setCurrentIndex(config_load_->findData("sun_earth"));
    history_checkbox_line_->setChecked(true);
    object_area_->resetObjects();
    resetTimestepForConfig();
    plotframe_->setGridVisible();
    resetView();
    resetObjectUndo();
}

void QTCentralWidget::loadConfig()
{
    onObjectsChanged();
    std::string path = std::string(__FILE__).substr(0, std::string(__FILE__).find_last_of("/")) + "/../config/"+config_load_->currentData().toString().toStdString();
    object_area_->clearEntries();
    auto lines = IOParser::fileAsLines(path);
    for(auto& line : lines)
    {
        object_area_->createObject(line);
    }
    object_area_->numberDuplicateNames();
    resetTimestepForConfig();
    resetObjectUndo();
}

void QTCentralWidget::resetTimestepForConfig()
{
    const QString name = config_load_->currentData().toString();
    double days = 0.001;
    if(name == "four_suns")
    {
        days = 0.0001;
    }
    else if(sim_checkbox_->currentText() == "RK4" &&
            (name == "sun_earth" || name == "sun_earth_moon" ||
             name == "solar_system" || name == "two_suns"))
    {
        days = 0.01;
    }
    timestep_box_->setValue(days);
}

void QTCentralWidget::saveConfig()
{
    QString save_name = save_name_->text();
    std::string path = std::string(__FILE__).substr(0, std::string(__FILE__).find_last_of("/")) + "/../config/"+save_name.toStdString();
    config_load_->addItem(save_name, save_name);
    object_area_->save(path);
}

void QTCentralWidget::updateTimer()
{
    plot_update_timer_->stop();
    plot_update_timer_->start(ms_per_update_);
}

void QTCentralWidget::createSolver(const std::vector<Object>& objects)
{
    if(QString::compare(sim_checkbox_->currentText(), QString("RK4")) == STR_EQUAL)
    {
        simulation_ = std::make_unique<SimulationRK4>(objects);
    }
    else
    {
        simulation_ = std::make_unique<SimulationEuler>(objects);
    }
    simulation_->setTimestepInDays(timestep_box_->value());
}

void QTCentralWidget::onObjectsChanged()
{
    plotframe_->cancelBodyDrag();
    if(simulation_)
    {
        plot_update_timer_->stop();
        simulation_.reset();
        drag_undo_.clear();
        object_area_->showSetup();
        incomplete_edit_ = false;
        updateObjectHint();
        emit simulationAborted();
    }
    preview_timer_->start(150);
}

void QTCentralWidget::showPreview()
{
    if(simulation_)   // inzwischen wurde neu gestartet
    {
        return;
    }
    resetSetupHistory(/*keep_view=*/false);
}

std::vector<Object> QTCentralWidget::resetSetupHistory(bool keep_view)
{
    int followNumber = plotframe_->followNumber();
    auto objects = object_area_->generateObjects(followNumber);
    plotframe_->resetHistory(objects, keep_view, followNumber);
    return objects;
}

/***************************************
 * QTObjectArea
 ***************************************/
QTObjectArea::QTObjectArea(QWidget* parent)
    : QTableWidget(parent)
{
    number_locale_ = locale();
    number_locale_.setNumberOptions(QLocale::OmitGroupSeparator | QLocale::RejectGroupSeparator);
    setColumnCount(7);
    setItemDelegateForColumn(1, new BodyNameDelegate(this));
    auto* motion = new MotionDelegate(this);
    for(int col = 2; col <= 5; ++col)
        setItemDelegateForColumn(col, motion);
    mass_input_ = new BodyNumberInput(-BodyNumberInput::massLimit, BodyNumberInput::massLimit, this);
    mass_input_->setBottom(0.);
    setItemDelegateForColumn(6, new MassDelegate(mass_input_, this));
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    verticalHeader()->setVisible(false);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);

    creator_ = new QPushButton("+");
    creator_->setMinimumWidth(20);
    creator_->setMaximumWidth(60);
    connect(creator_, &QPushButton::clicked, this, [this]() {
        finishCellEdit();
        if(!playback_)
        {
            createEntry();
            emit editFinished();
        }
        else if(paused_)
            emit addFrameBodyRequested();
    });
    connect(this, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if(!paused_)
            return;
        const bool presetEditor = item->column() == 1 && qobject_cast<BodyNameBox*>(cellWidget(item->row(), 1));
        if(item->column() == 1 && !presetEditor)
            numberDuplicateName(item->row());
        emit frameEdited();
        // Editable preset names commit on activation or editingFinished.
        if(!presetEditor)
            emit editFinished();
    });
    
    setRowCount(current_row_+1);
    setCellWidget(current_row_, 0, creator_);
    for(int j = 1; j < columnCount(); ++j) {
        setItem(current_row_, j, new QTableWidgetItem());
        item(current_row_, j)->setFlags(Qt::NoItemFlags);
    }
    setColumnWidth(0, 30);
    
    createInitialObjects();
    retranslateUi();
}

void QTObjectArea::unlockNegativeMasses()
{
    if(mass_input_->bottom() < 0.)
        return;
    mass_input_->setBottom(-std::numeric_limits<double>::infinity());
    for(auto* entry : entries_)
        entry->unlockNegativeMasses();
}

QSize QTObjectArea::sizeHint() const
{
    QSize size = QTableWidget::sizeHint();
    size.setWidth(horizontalHeader()->length() + verticalScrollBar()->sizeHint().width() + 2 * frameWidth());
    return size;
}

void QTObjectArea::changeEvent(QEvent* event)
{
    QTableWidget::changeEvent(event);
    if(event->type() == QEvent::LanguageChange)
        retranslateUi();
}

QStringList QTObjectArea::columnLabels() const
{
    return {"", tr("Name"), "x (m)", "y (m)", "v_x (m/s)", "v_y (m/s)", tr("Mass (kg)")};
}

void QTObjectArea::retranslateUi()
{
    const QSignalBlocker blocker(this);
    setHorizontalHeaderLabels(columnLabels());
    creator_->setToolTip(tr("Add a body"));
    for(int row = 0; row < rowCount() - 1; ++row)
        cellWidget(row, 0)->setToolTip(tr("Remove this body"));
    viewport()->update();
}

void QTObjectArea::clearFrameRows()
{
    // Keep the setup editors (including unfinished entries) when returning to setup.
    // Playback rows sit between the hidden setup editors and the shared + button.
    while(rowCount() > static_cast<int>(current_row_) + 1)
        removeRow(rowCount() - 2);
}

void QTObjectArea::showSetup()
{
    const QSignalBlocker blocker(this);
    playback_ = false;
    paused_ = false;
    clearFrameRows();
    for(uint row = 0; row < current_row_; ++row)
        showRow(row);
    creator_->setEnabled(true);
}

void QTObjectArea::showFrame(const BodyHistory& history, bool paused)
{
    const QSignalBlocker blocker(this);
    playback_ = true;
    paused_ = paused;
    clearFrameRows();
    for(uint row = 0; row < current_row_; ++row)
        hideRow(row);
    creator_->setEnabled(paused);
    const auto objects = history.objects();
    for(size_t i = 0; i < objects.size(); ++i)
    {
        insertFrameRow(history.roster()->at(i)->number, QString::fromStdString(objects[i].getName()));
        writeFrameValues(current_row_ + i, objects[i]);
        item(current_row_ + i, 6)->setData(Qt::UserRole, objects[i].getMass());
    }
}

void QTObjectArea::insertFrameRow(int number, const QString& bodyName)
{
    const int row = rowCount() - 1;
    insertRow(row);
    auto* remove = new QPushButton("×");
    remove->setToolTip(tr("Remove this body"));
    remove->setEnabled(paused_);
    setCellWidget(row, 0, remove);
    const QPersistentModelIndex index(model()->index(row, 1));
    connect(remove, &QPushButton::clicked, this, [this, index]() {
        if(!paused_ || !index.isValid())
            return;
        finishCellEdit();
        {
            const QSignalBlocker blocker(this);
            removeRow(index.row());
        }
        emit frameEdited();
        emit editFinished();
    });

    auto* name = new QTableWidgetItem(bodyName);
    name->setData(Qt::UserRole, number);
    setItem(row, 1, name);
    for(int col = 2; col < columnCount(); ++col)
        setItem(row, col, new QTableWidgetItem());
    if(!paused_)
        for(int col = 1; col < columnCount(); ++col)
            item(row, col)->setFlags(item(row, col)->flags() & ~Qt::ItemIsEditable);
}

void QTObjectArea::addFrameRow(int number)
{
    const int row = rowCount() - 1;
    BodyNameBox* name;
    {
        const QSignalBlocker blocker(this);
        insertFrameRow(number, {});
        writeFrameValues(row, Object(0., 0., 0., 0., 1e22, ""));
        name = installFrameNameBox(row, {});
    }
    emit frameEdited();
    emit editFinished();
    setCurrentCell(row, 1);
    name->setFocus();
}

BodyNameBox* QTObjectArea::installFrameNameBox(int row, const QString& bodyName)
{
    auto* name = new BodyNameBox();
    name->setInsertPolicy(QComboBox::NoInsert);
    name->setBodyName(bodyName);
    setCellWidget(row, 1, name);
    const QPersistentModelIndex index(model()->index(row, 1));
    const auto fillPreset = [this, index](const QString& text) {
        for(const auto& preset : QTObjectBox::presets())
        {
            if(text.compare(QString::fromStdString(preset.getName()), Qt::CaseInsensitive) != 0)
                continue;
            const QSignalBlocker blocker(this);
            writeFrameValues(index.row(), preset);
            break;
        }
    };
    connect(name, &BodyNameBox::bodyNameChanged, this, [this, index, name, fillPreset](const QString& key) {
        if(!index.isValid())
            return;
        // A hidden preset has no dropdown item to activate. Fill it before staging the name.
        if(name->findData(key) < 0)
            fillPreset(key);
        item(index.row(), 1)->setText(key);
    });
    connect(name, QOverload<int>::of(&QComboBox::activated), this, [this, index, name, fillPreset](int) {
        if(!index.isValid())
            return;
        fillPreset(name->bodyName());
        emit frameEdited();
    });
    watchNameEdits(name, row);
    return name;
}

void QTObjectArea::writeFrameValues(int row, const Object& body)
{
    int col = 2;
    for(double value : {body.getX(), body.getY(), body.getVx(), body.getVy()})
        item(row, col++)->setData(Qt::EditRole, value);
    const int precision = paused_ ? QLocale::FloatingPointShortest : 6;
    item(row, col)->setText(number_locale_.toString(body.getMass(), 'g', precision));
}

void QTObjectArea::updateReadouts(const std::vector<Object>& objects)
{
    const QSignalBlocker blocker(this);
    for(size_t i = 0; i < objects.size(); ++i)
        writeFrameValues(current_row_ + i, objects[i]);
}

QString QTObjectArea::readFrame(std::vector<BodyRow>& rows) const
{
    std::set<std::pair<double, double>> positions;
    for(int row = current_row_; row < rowCount() - 1; ++row)
    {
        const int rowNumber = row - int(current_row_) + 1;
        const auto name = item(row, 1)->text();
        const bool newBody = qobject_cast<BodyNameBox*>(cellWidget(row, 1)) != nullptr;
        if(name.trimmed().isEmpty())
        {
            if(newBody)
                continue;
            return tr("Row %1: enter a name.").arg(rowNumber);
        }
        std::array<double, 5> values;
        bool occupied = false;
        for(int i = 0; i < 5; ++i)
        {
            const auto data = item(row, i + 2)->data(Qt::EditRole);
            bool ok;
            values[i] = i < 4 ? data.toDouble(&ok) : tableNumber(data.toString(), number_locale_, ok);
            if(!ok || !std::isfinite(values[i]))
                return tr("Row %1: enter a finite number for %2.").arg(rowNumber).arg(columnLabels().at(i + 2));
            if(i == 1 && !positions.emplace(values[0], values[1]).second)
            {
                occupied = true;
                break;
            }
        }
        if(occupied)
        {
            // Keep the new row editable. It joins the simulation once its position is free.
            if(newBody)
                continue;
            return tr("Row %1: another body is already at this position.").arg(rowNumber);
        }
        if(values[4] == 0.)
            return QStringLiteral("#%1: %2 ≠ 0").arg(rowNumber).arg(tr("Mass (kg)"));
        const double loadedMass = item(row, 6)->data(Qt::UserRole).toDouble();
        if(mass_input_->bottom() == 0. && values[4] != loadedMass && (values[4] < 0. || loadedMass < 0.))
            return tr("Row %1: mass must be positive.").arg(rowNumber);
        Object body(values[0], values[1], values[2], values[3], values[4], name.toStdString());
        rows.push_back({item(row, 1)->data(Qt::UserRole).toInt(), body});
    }
    return {};
}

// Save the editable rows themselves so Undo also preserves incomplete entries and
// the full precision of paused cells. Each snapshot belongs to a single setup or paused frame.
QByteArray QTObjectArea::editState() const
{
    QByteArray state;
    QDataStream out(&state, QIODevice::WriteOnly);
    if(!playback_)
    {
        for(uint row = 0; row < current_row_; ++row)
        {
            out << static_cast<BodyNameBox*>(cellWidget(row, 1))->bodyName();
            for(int col = 2; col < columnCount(); ++col)
                out << static_cast<QDoubleSpinBox*>(cellWidget(row, col))->value();
        }
    }
    else
    {
        for(int row = current_row_; row < rowCount() - 1; ++row)
        {
            out << item(row, 1)->data(Qt::UserRole).toInt() << item(row, 1)->text()
                << bool(cellWidget(row, 1)) << item(row, 6)->data(Qt::UserRole);
            for(int col = 2; col < columnCount(); ++col)
                out << item(row, col)->data(Qt::EditRole);
        }
    }
    return state;
}

void QTObjectArea::restoreEditState(const QByteArray& state)
{
    const QSignalBlocker blocker(this);
    QDataStream in(state);
    if(!playback_)
    {
        uint row = 0;
        while(!in.atEnd())
        {
            if(row == current_row_)
                createEntry();
            QString name;
            in >> name;
            static_cast<BodyNameBox*>(cellWidget(row, 1))->setBodyName(name);
            for(int col = 2; col < columnCount(); ++col)
            {
                double value;
                in >> value;
                static_cast<QDoubleSpinBox*>(cellWidget(row, col))->setValue(value);
            }
            ++row;
        }
        while(current_row_ > row)
            removeEntry(ids_.back());
    }
    else
    {
        clearFrameRows();
        while(!in.atEnd())
        {
            const int row = rowCount() - 1;
            int number;
            QString name;
            bool hasNameBox;
            QVariant originalMass;
            in >> number >> name >> hasNameBox >> originalMass;
            insertFrameRow(number, name);
            if(hasNameBox)
                installFrameNameBox(row, name);
            item(row, 6)->setData(Qt::UserRole, originalMass);
            for(int col = 2; col < columnCount(); ++col)
            {
                QVariant value;
                in >> value;
                item(row, col)->setData(Qt::EditRole, value);
            }
        }
    }
}

void QTObjectArea::finishCellEdit()
{
    // Toolbar actions and the Space shortcut can run while a cell editor still has focus.
    QWidget* editor = QApplication::focusWidget();
    if(editor && isAncestorOf(editor))
        editor->clearFocus();
    if((!playback_ || paused_) && numberDuplicateNames())
    {
        if(paused_)
            emit frameEdited();
        else
            emit objectsChanged();
    }
    emit editFinished();
}

bool QTObjectArea::moveBody(int number, const QPointF& position)
{
    if(!playback_)
    {
        if(number < 0 || static_cast<size_t>(number) >= preview_ids_.size())
            return false;
        const auto it = std::find(ids_.begin(), ids_.end(), preview_ids_[number]);
        if(it == ids_.end())
            return false;
        const QSignalBlocker blocker(this);
        entries_[it - ids_.begin()]->setPosition(position);
        return true;
    }

    if(!paused_)
        return false;
    for(int row = current_row_; row < rowCount() - 1; ++row)
    {
        if(item(row, 1)->data(Qt::UserRole).toInt() != number)
            continue;
        {
            const QSignalBlocker blocker(this);
            int col = 2;
            for(double value : {position.x(), position.y()})
            {
                auto* cell = item(row, col++);
                if(value != cell->data(Qt::EditRole).toDouble())
                    cell->setData(Qt::EditRole, QString::number(value, 'g', std::numeric_limits<double>::max_digits10));
            }
        }
        emit frameEdited(); // Stage both coordinates together.
        return true;
    }
    return false;
}

void QTObjectArea::save(std::string filename) const
{
    std::ifstream file(filename);
    std::string newFilename = filename;
    int counter = 0;
    while(file.good())
    {
        counter++;
        newFilename = filename +"_"+ std::to_string(counter);
        file.close();
        file.open(newFilename);
    }
    filename = newFilename;

    std::ofstream newFile(filename);
    if(!newFile.is_open())
    {
        std::cerr << "Failed to open file: " << filename << std::endl;
        exit(1);
    }

    for(auto& entry : entries_)
    {
        newFile << entry->to_string() << std::endl;
    }
    newFile.close();
}

void QTObjectArea::clearEntries()
{
    for(uint i = ids_.size(); i > 0; i--)
    {
        removeEntry(ids_[i - 1]);
    }
}

void QTObjectArea::resetObjects()
{
    clearEntries();
    createInitialObjects();
}

void QTObjectArea::createObject(std::string content)
{
    createEntry();
    entries_.back()->fill_all(content);
}

void QTObjectArea::createInitialObjects()
{
    createEntry();
    createEntry();
    entries_[0]->fill("Sun");
    entries_[1]->fill("Earth");
}

void QTObjectArea::createEntry()
{
    uint id = getID();
    ids_.push_back(id);

    auto* object_box = new QTObjectBox();
    if(mass_input_->bottom() < 0.)
        object_box->unlockNegativeMasses();
    entries_.push_back(object_box);

    QPushButton* del_button = new QPushButton("x");
    del_button->setToolTip(tr("Remove this body"));
    del_button->setMinimumWidth(20);
    del_button->setMaximumWidth(60);
    connect(del_button, &QPushButton::clicked, this, [this, id]() {
        finishCellEdit();
        removeEntry(id);
        emit editFinished();
    });
    del_buttons_.push_back(del_button);

    insertRow(current_row_);
    uint i=0;
    setCellWidget(current_row_, i++, del_button);

    for(auto type : {QTObjectBox::NAME, QTObjectBox::X, QTObjectBox::Y,
                     QTObjectBox::V_X, QTObjectBox::V_Y, QTObjectBox::MASS})
    {
        QWidget* box = object_box->getBox(type);
        setCellWidget(current_row_, i++, box);
        watchEdits(box, current_row_);
    }
    current_row_++;
    emit objectsChanged();
}

std::vector<Object> QTObjectArea::generateObjects(int& followNumber)
{
    // History renumbers the accepted bodies from zero. The setup row ID survives edits.
    std::optional<uint> followedRow;
    if(followNumber >= 0 && static_cast<size_t>(followNumber) < preview_ids_.size())
        followedRow = preview_ids_[followNumber];
    followNumber = -1;
    std::vector<Object> objects;
    preview_ids_.clear();
    for(size_t row = 0; row < entries_.size(); ++row)
    {
        std::unique_ptr<Object> obj(entries_[row]->generateObject());
        if(obj)
        {
            bool unique_pos = true;
            for (auto& other : objects)
            {
                if(other.getPosition() == obj->getPosition())
                {
                    unique_pos = false;
                }
            }
            if(unique_pos)
            {
                if(followedRow == ids_[row])
                    followNumber = static_cast<int>(objects.size());
                objects.push_back(*obj);
                preview_ids_.push_back(ids_[row]);
            }
        }
    }
    return objects;
}

void QTObjectArea::removeEntry(uint id)
{
    uint row_idx = std::distance(ids_.begin(), std::find(ids_.begin(), ids_.end(), id));
    {
        const QSignalBlocker blocker(this);
        removeRow(row_idx);
    }

    ids_.erase(ids_.begin()+row_idx);
    del_buttons_[row_idx]->deleteLater();
    del_buttons_.erase(del_buttons_.begin()+row_idx);
    entries_[row_idx]->deleteLater();
    entries_.erase(entries_.begin()+row_idx);

    current_row_--;
    emit objectsChanged();
}

QString QTObjectArea::rowName(int row) const
{
    return playback_ ? item(row, 1)->text() : static_cast<BodyNameBox*>(cellWidget(row, 1))->bodyName();
}

bool QTObjectArea::numberDuplicateNames()
{
    // Reserve all explicit names when loading a configuration or combining bodies at day zero.
    QSet<QString> seen;
    bool changed = false;
    for(int row = playback_ ? static_cast<int>(current_row_) : 0; row < rowCount() - 1; ++row)
    {
        const auto name = rowName(row);
        if(seen.contains(name) && numberDuplicateName(row))
            changed = true;
        seen.insert(name);
    }
    return changed;
}

bool QTObjectArea::numberDuplicateName(int row)
{
    const QString name = rowName(row);
    if(name.trimmed().isEmpty())
        return false;
    QSet<QString> used;
    for(int r = playback_ ? static_cast<int>(current_row_) : 0; r < rowCount() - 1; ++r)
        if(r != row)
            used.insert(rowName(r));
    if(!used.contains(name))
        return false;

    // Keep the suffix format used by the configuration files and by the icon lookup.
    const auto stem = [](const QString& text) {
        int end = text.size();
        while(end > 0 && text.at(end - 1).isDigit())
            --end;
        return text.left(end);
    };
    const QLatin1String fixedSuffix(Object::fixedSuffix.data());
    const QString marker = name.endsWith(fixedSuffix) ? QString(fixedSuffix) : QString();
    const QString base = stem(name.left(name.size() - marker.size()));
    qint64 next = 2;
    for(const auto& other : used)
    {
        if(!marker.isEmpty() && !other.endsWith(marker))
            continue;
        const QString numbered = other.left(other.size() - marker.size());
        if(stem(numbered) == base)
            next = std::max(next, qint64(numbered.mid(base.size()).toInt()) + 1);
    }
    QString unique;
    do {
        unique = base + QString::number(next++) + marker;
    } while(used.contains(unique));

    const QSignalBlocker blocker(this);
    if(auto* box = qobject_cast<BodyNameBox*>(cellWidget(row, 1)))
        box->setBodyName(unique);
    if(playback_)
        item(row, 1)->setText(unique);
    return true;
}

void QTObjectArea::watchNameEdits(BodyNameBox* name, int row)
{
    const QPersistentModelIndex index(model()->index(row, 1));
    const auto finish = [this, index]() {
        if(!index.isValid() || signalsBlocked() || isRowHidden(index.row()))
            return;
        if(numberDuplicateName(index.row()))
        {
            if(playback_)
                emit frameEdited();
            else
                emit objectsChanged();
        }
        emit editFinished();
    };
    connect(name, QOverload<int>::of(&QComboBox::activated), this, finish);
    connect(name->lineEdit(), &QLineEdit::editingFinished, this, finish);
}

void QTObjectArea::watchEdits(QWidget* widget, int row)
{
    if(auto* name = qobject_cast<BodyNameBox*>(widget))
    {
        connect(name, &BodyNameBox::bodyNameChanged, this, &QTObjectArea::objectsChanged);
        watchNameEdits(name, row);
    }
    else if(auto* edit = qobject_cast<QLineEdit*>(widget))
    {
        connect(edit, &QLineEdit::textChanged, this, &QTObjectArea::objectsChanged);
    }
    else if(auto* spin = qobject_cast<QDoubleSpinBox*>(widget))
    {
        connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
                this, &QTObjectArea::objectsChanged);
        connect(spin, &QDoubleSpinBox::editingFinished, this, &QTObjectArea::editFinished);
    }
}
