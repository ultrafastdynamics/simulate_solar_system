#pragma once

#include <QMainWindow>
#include <QWidget>
#include <QString>
#include <QDoubleSpinBox>
#include <QScrollArea>
#include <QTableWidget>
#include <QTimer>
#include <QElapsedTimer>
#include <QLocale>
#include <QPalette>
#include <QTranslator>
#include <array>
#include <utility>
#include <vector>
#include <memory>

//forward declarations
class QComboBox;
class QFrame;
class QGridLayout;
class QPushButton;
class QLabel;
class QSpinBox;
class QAction;
class QToolBar;
class QTimer;
class QCheckBox;
class QScienceSpinBox;
class QLineEdit;
class QTCentralWidget;
class QTObjectArea;
class QTObjectBox;
class BodyNameBox;
class QTBox;
class QCPItemPixmap;
class QTPlotframe;
class Simulation;
class Object;
class BodyHistory;
struct BodyRow;
class QShortcut;

// reimplement DoubleSpinBox to select text on focus
class MyDoubleSpinBox : public QDoubleSpinBox {
    Q_OBJECT

protected:
    void focusInEvent(QFocusEvent* event) override {
        QDoubleSpinBox::focusInEvent(event); 
        QTimer::singleShot(0, this, &QDoubleSpinBox::selectAll);
    }
};

class QTWindow : public QMainWindow
{
    Q_OBJECT

    public:
    QTWindow(QWidget *parent = nullptr);

    ~QTWindow();
    void setGerman(bool enabled);

    signals:
    void languageChanged(bool german);

    private slots:
    void run();
    void togglePause();
    void setDarkMode(bool enabled);

    private:
    void changeEvent(QEvent* event) override;
    void retranslateUi();
    QTranslator german_text_;
    QTranslator qt_german_text_;
    bool german_ = false;
    QToolBar* toolbar_;
    QAction* reset_;
    QAction* dark_mode_;
    QAction* language_;
    QLabel* speed_label_;
    QTCentralWidget* central_widget_;
    const QPalette light_palette_;
    const QString light_stylesheet_;
    QAction* start_;
    QAction* restart_;
    QAction* back_to_latest_;
    bool is_paused_{false};
    bool sim_active_ = false;
    QShortcut* short_pause_;
    void onStartPause();
    void updateStartButton();
};

class QTCentralWidget : public QWidget
{
    Q_OBJECT

    public:
    QTCentralWidget(QWidget *parent = nullptr);
    ~QTCentralWidget();

    void run();
    void showPausedFrame();
    bool finishBodyEdit();
    bool incompleteBodyEdit() const { return incomplete_edit_; }
    void backToLatest();
    QDoubleSpinBox* getDaysPerUpdateBox();
    QTPlotframe* plotframe_;

    public slots:
    void updatePlot();
    void stop();
    void proceed();
    void resetSettings();
    void loadConfig();
    void saveConfig();
    void toggleSave();
    void toggleGrid();
    void togglePause(bool is_paused);
    void onObjectsChanged();
    void showPreview();

    private:
    void changeEvent(QEvent* event) override;
    void retranslateUi();
    void updateObjectHint();
    void updateBodyLabels();
    QLabel* numerics_label_;
    QLabel* timestep_label_;
    QLabel* sim_label_;
    QLabel* feature_label_;
    QLabel* follow_label_;
    QLabel* obj_label_;
    QLabel* config_label_;
    QLabel* vel_label_;
    QPushButton* reset_view_;
    QPushButton* load_button_;
    void stageBodyEdits();
    void recordObjectEdit();
    void resetObjectUndo();
    void undoObjectEdit();
    struct ObjectEdit;
    std::vector<ObjectEdit> object_edits_;
    QLabel* object_hint_;
    QElapsedTimer object_refresh_;
    bool incomplete_edit_ = false;
    void createSolver(const std::vector<Object>& objects);
    void resetTimestepForConfig();
    void updateTimer();
    void updateBodyControls();
    void resetView();
    std::unique_ptr<Simulation> simulation_;
    double ms_per_update_{20};
    QTimer* plot_update_timer_{};
    QTObjectArea* object_area_;
    QCheckBox* history_checkbox_line_;
    QGridLayout* vel_grid_;
    QComboBox* sim_checkbox_;
    MyDoubleSpinBox* timestep_box_;
    QComboBox* follow_box_;
    QComboBox* config_load_;
    QLabel* save_label_;
    QLineEdit* save_name_;
    QPushButton* save_button_;
    MyDoubleSpinBox* days_per_update_box_;
    QTimer* preview_timer_ = nullptr;
    bool eventFilter(QObject*, QEvent*);

    signals:
    void simulationAborted();
    void bodyEditsChanged();
};

class QTObjectArea : public QTableWidget
{
    Q_OBJECT

    public:
    QTObjectArea(QWidget* parent = nullptr);
    std::vector<Object> generateObjects();
    void resetObjects();
    void clearEntries();
    void createObject(std::string content);
    void save(std::string filename) const;
    void showFrame(const BodyHistory& history, bool paused);
    void showSetup();
    bool isPaused() const { return paused_; }
    void updateReadouts(const std::vector<Object>& objects);
    void addFrameRow(int number);
    QString readFrame(std::vector<BodyRow>& rows) const;
    void finishCellEdit();
    QByteArray editState() const;
    void restoreEditState(const QByteArray& state);
    bool moveBody(int number, const QPointF& position);

    private slots:
    void createEntry();

    private:
    void changeEvent(QEvent* event) override;
    void retranslateUi();
    QStringList columnLabels() const;
    QLocale number_locale_;
    void writeFrameValues(int row, const Object& body);
    void insertFrameRow(int number, const QString& name);
    BodyNameBox* installFrameNameBox(int row, const QString& name);
    void clearFrameRows();
    bool playback_ = false;
    bool paused_ = false;
    void createInitialObjects();
    void removeEntry(uint id);
    void watchEdits(QWidget* widget);
    // void fillBoxes(uint id, QString text);
    static uint getID(){static uint id=0; return id++;};
    std::vector<QTObjectBox*> entries_;
    std::vector<QPushButton*> del_buttons_;
    uint current_row_{0};
    QPushButton* creator_{};
    std::vector<uint> ids_;
    std::vector<uint> preview_ids_; // History numbers index the valid, distinct setup bodies.
    
    signals:
    void addFrameBodyRequested();
    void frameEdited();
    void objectsChanged();
    void editFinished();
};
