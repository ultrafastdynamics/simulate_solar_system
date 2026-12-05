#pragma once

#include "body_history.hpp"
#include <limits>
#include <optional>
#include <vector>
#include <string>
#include <QWidget>
#include <QFrame>
#include <QPixmap>
#include <QString>
#include <QColor>
#include <QVector>
#include <QTimer>
#include <QDir>
#include <fstream>

class QMouseEvent;
class QCustomPlot;
class QColor;
class QCPAxis;
class QCPCurve;
class QCPItemPixmap;
class QCPItemText;
class QCPRange;
class Object;

class QTPlotframe : public QFrame
{

    Q_OBJECT

    public : 

    QTPlotframe(QWidget *parent);

    QCustomPlot* getPlot();

    const std::vector<QCustomPlot*>& getVelocityPlots();

    void update(const std::vector<double>& state, const std::vector<double>& trajectory);

    void resetHistory(const std::vector<Object>& objects, bool keep_view = false, int followNumber = -1);
    bool isDraggingBody() const { return body_drag_.has_value(); }
    void cancelBodyDrag();
    void stagePlaybackMove(int number, const QPointF& position);
    void restoreFrame(const BodyHistory::SavedFrame& saved);
    const BodyHistory& history() const { return history_; }
    void stageRows(const std::vector<BodyRow>& rows);
    int newBodyNumber() { return history_.newBodyNumber(); }
    void setIncompleteRow(bool incomplete) { incomplete_row_ = incomplete; }
    void showFullHistory();
    bool resumeFromCurrentFrame(); // Returns true if the solver needs to restart at this frame.

    void setStepsPerTrajectoryUpdate(unsigned int steps);

    void useDarkmode(bool darkmode = false);

    void clearTrajectories();

    void showTrajectoryLines(bool show);

    double getKeplerArea();

    const std::vector<std::string>& getNames();

    void followObject();
    void setFollowIndex(int index);
    void toggleGrid();
    void setGridVisible();
    int followIndex() const { return follow_index_; }
    int followNumber() const;

    void resetView();
    void showLatest();
    void rewindToStart();

    private slots:

    void onXRangeChanged(const QCPRange& range); //prevents infinite zoom in
    void onYRangeChanged(const QCPRange& range);
    void zoom(double factor);
    void move(double x_factor, double y_factor);

    protected :

    QCPItemPixmap* setUpPixmapItem(const QPixmap& icon, const std::string& name);

    QString formatPixmapName(const std::string& name);

    void setAllColors();

    bool eventFilter(QObject* obj, QEvent* event) override;

    // QString getIconDir();
    QDir getIconDir();

    QCustomPlot* plot_{};
    QCPItemText* day_label_;
    std::vector<QCPItemText*> body_labels_;
    std::vector<std::string> names_{};
    std::vector<QPixmap> icons_{};
    std::vector<QCPItemPixmap*> pixmaps_items_{};
    BodyHistory history_;
    BodyHistory::Roster displayed_bodies_;
    struct VelocityRange
    {
        void include(double vx, double vy);
        double min = std::numeric_limits<double>::max();
        double max = std::numeric_limits<double>::lowest();
    };
    std::vector<VelocityRange> velocity_ranges_;
    std::vector<QCPCurve*> line_curves_;
    std::vector<QCustomPlot*> velocity_plots_{};
    std::ifstream results_;
    double initial_dimension_{1e11};
    bool darkmode_ = false;
    int follow_index_{-1};

    private:
    void keepAspectRatio(const QSize& plot_size);
    QSizeF minimumViewSize() const;
    void scrollHistory(int steps_back);
    void showSelectedFrame();
    void syncBodyItems(int followNumber);
    enum class RenderMode { Full, Append, Preview };
    void renderFrame(RenderMode mode = RenderMode::Full);
    void drawHistory(RenderMode mode);
    QTimer scrub_detail_timer_;
    bool history_sampled_ = false;
    void updateDayLabel();
    void changeEvent(QEvent* event) override;
    void clearBodyItems();

    struct BodyDrag
    {
        int index;
        QPoint press;
        QPointF origin;
        bool moving = false;
    };
    std::optional<BodyDrag> body_drag_;
    int bodyAt(const QPoint& pixel) const;
    bool handleBodyMouse(QMouseEvent* event);
    QPointF dragPosition(const QPoint& pixel) const;
    void dropBody(const QPoint& pixel);

    bool incomplete_row_ = false;
    double wheel_accum_ = 0.;
    bool   auto_fit_ = true;     // Gesamtansicht folgt der Fenstergröße
    QSizeF last_inner_size_;     // Größe des Achsenrechtecks beim letzten Anpassen
    
    double imageRadius() const;
    void updateImageSizes();
    void placeImage(QCPItemPixmap* item, double x, double y, double r);

    const double image_fraction_ = 0.03;   // Bildradius als Anteil des kleineren sichtbaren Achsenbereichs
    const double min_radius_     = 1e7;    // m, Untergrenze
    const double max_radius_     = 5e10;    // m, Untergrenze
    
    signals:
    void beforeBodyPick();
    void bodyDropped(int number, const QPointF& position);
    void bodiesChanged();
    void historyScrollRequested();
    void historyScrolled();   // Nutzer scrollt gerade durch die Vergangenheit
};
