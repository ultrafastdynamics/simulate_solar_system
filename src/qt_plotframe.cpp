#include "qt_plotframe.hpp"
#include "qt_box.hpp"
#include "qt_object_box.hpp"
#include "object.hpp"
#include "qcustomplot.h"
#include <QFont>
#include <QApplication>
#include <QKeyEvent>
#include <QToolTip>
#include <algorithm>
#include <cassert>
#include <ctype.h>
#include <sstream>

static std::array<QColor, 4> light_colors{Qt::white, Qt::cyan, Qt::magenta, Qt::yellow};

namespace {
class DayLabel final : public QCPItemText
{
public:
    using QCPItemText::QCPItemText;

protected:
    void selectEvent(QMouseEvent* event, bool, const QVariant& details, bool* stateChanged) override
    {
        // QCustomPlot's additive selection toggles the item on each click.
        QCPItemText::selectEvent(event, /*additive=*/true, details, stateChanged);
    }
};
}

QTPlotframe::QTPlotframe(QWidget *parent)
    : QFrame(parent)
{
    plot_ = new QCustomPlot(parent);
    plot_->installEventFilter(this);
    scrub_detail_timer_.setSingleShot(true);
    scrub_detail_timer_.setInterval(150);
    connect(&scrub_detail_timer_, &QTimer::timeout, this, [this]() { drawHistory(RenderMode::Full); });
    plot_->axisRect()->setBackground(QPixmap(QDir(getIconDir().canonicalPath() + "/space.jpg").canonicalPath()));
    for(auto& rect:  plot_->axisRects()){
        rect->setAutoMargins(QCP::MarginSide::msNone);
        rect->setMargins(QMargins(60, 30, 15, 30));
    }

    plot_->legend->setVisible(false);
    day_label_ = new DayLabel(plot_);
    connect(day_label_, &QCPAbstractItem::selectionChanged, this, [this]() { wheel_accum_ = 0.; });
    day_label_->setPositionAlignment(Qt::AlignLeft|Qt::AlignTop);
    day_label_->setTextAlignment(Qt::AlignLeft | Qt::AlignTop);
    day_label_->position->setType(QCPItemPosition::ptAxisRectRatio);
    day_label_->position->setCoords(0.02, 0.02); // place position at left/top of axis rect
    updateDayLabel();
    day_label_->setPadding(QMargins(1, 1, 3, 3)); // spacing around text
    
    const QFont label_font(font().family(), 16);
    day_label_->setFont(label_font); // make font a bit larger

    day_label_->setSelectedFont(label_font);
    day_label_->setSelectedColor(Qt::black);
    //day_label_->setSelectedPen(QPen(QColor(60, 100, 160)));      // gedämpftes Blau, gleiche Strichstärke
    day_label_->setSelectedBrush(QBrush(QColor(255,150,60))); 

    // (see QCPAxisRect::setupFullAxesBox for a quicker method to do this)
    plot_->xAxis2->setVisible(true);
    plot_->xAxis2->setTickLabels(false);
    plot_->yAxis2->setVisible(true);
    plot_->yAxis2->setTickLabels(false);
    // prevent infinite zoom:
    connect(plot_->xAxis, SIGNAL(rangeChanged(QCPRange)), this, SLOT(onXRangeChanged(QCPRange)));
    connect(plot_->yAxis, SIGNAL(rangeChanged(QCPRange)), this, SLOT(onYRangeChanged(QCPRange)));
    
    // Allow user to drag axis ranges with mouse, zoom with mouse wheel and select graphs by clicking:
    plot_->xAxis->setRange(-initial_dimension_, initial_dimension_);
    plot_->yAxis->setRange(-initial_dimension_, initial_dimension_);
    plot_->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom | QCP::iSelectPlottables | QCP::iSelectItems);
    setAllColors();
    connect(new QShortcut(Qt::Key_Plus, this), &QShortcut::activated, this, [&](){zoom(0.9);});
    connect(new QShortcut(Qt::Key_Minus, this), &QShortcut::activated, this, [&](){zoom(1.1);});
    connect(new QShortcut(Qt::Key_Up, this), &QShortcut::activated, this, [&](){move(0, 0.1);});
    connect(new QShortcut(Qt::Key_Down, this), &QShortcut::activated, this, [&](){move(0, -0.1);});
    connect(new QShortcut(Qt::Key_Left, this), &QShortcut::activated, this, [&](){move(-0.1, 0);});
    connect(new QShortcut(Qt::Key_Right, this), &QShortcut::activated, this, [&](){move(0.1, 0);});
    connect(plot_, &QCustomPlot::mousePress, this, [this](QMouseEvent*) { auto_fit_ = false; });
    connect(plot_, &QCustomPlot::mouseWheel, this, [this](QWheelEvent*) { auto_fit_ = false; });

}

void QTPlotframe::syncBodyItems(int followNumber)
{
    const auto& bodies = history_.roster();
    std::vector<std::string> names;
    for(const auto& track : *bodies)
    {
        const auto* change = history_.pendingValue(track->number);
        names.push_back((change ? *change : track->definitionAt(history_.index())).getName());
    }
    if(bodies == displayed_bodies_ && names == names_)
        return;

    clearBodyItems();
    names_ = std::move(names);
    displayed_bodies_ = bodies;
    follow_index_ = -1;
    velocity_ranges_.resize(bodies->size());
    for(size_t i = 0; i < bodies->size(); ++i)
    {
        if(bodies->at(i)->number == followNumber)
            follow_index_ = static_cast<int>(i);
        const auto& name = names_[i];
        auto pixmap = QPixmap(formatPixmapName(name));
        if(pixmap.isNull() && Object::isFixedName(name))
            pixmap.load(formatPixmapName(name.substr(0, name.size() - Object::fixedSuffix.size())));
        if(pixmap.isNull())
        {
            pixmap = QPixmap(formatPixmapName("default"));
        }
        icons_.push_back(pixmap);
        pixmaps_items_.push_back(setUpPixmapItem(icons_[i], names_[i]));

        line_curves_.push_back(new QCPCurve(plot_->xAxis, plot_->yAxis));
        line_curves_[i]->setPen(QPen(light_colors[bodies->at(i)->number % light_colors.size()]));
        
        velocity_plots_.push_back(new QCustomPlot());
        velocity_plots_[i]->addGraph();
        velocity_plots_[i]->addGraph();
        velocity_plots_[i]->yAxis->ticker()->setTickCount(3);
        velocity_plots_[i]->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom);
        velocity_plots_[i]->axisRect()->setRangeZoom(Qt::Horizontal);
        velocity_plots_[i]->axisRect()->setRangeDrag(Qt::Horizontal);
    }
    setAllColors();

    emit bodiesChanged();
}

void QTPlotframe::resetHistory(const std::vector<Object>& objects, bool keep_view, int followNumber)
{
    cancelBodyDrag();
    history_.reset(objects);
    incomplete_row_ = false;
    wheel_accum_ = 0.;
    syncBodyItems(followNumber);

    double extent = 0.;
    for(const auto& object : objects)
        extent = std::max({extent, std::fabs(object.getX()), std::fabs(object.getY())});
    const double new_dimension = 1.2 * extent;

    // Nur neu einpassen, wenn sich die Ausdehnung der Objekte wirklich geändert hat.
    // So bleibt dein Zoom erhalten, wenn du z.B. nur einen Namen tippst oder neu startest.
    if(new_dimension > 0. && std::fabs(new_dimension - initial_dimension_) > 1e-9 * new_dimension)
    {
        initial_dimension_ = new_dimension;
        if(!keep_view)
        {
            auto_fit_ = true;
            keepAspectRatio(plot_->size());
        }
    }
    renderFrame();
}

QString QTPlotframe::formatPixmapName(const std::string& name)
{
    size_t length = name.length();
    // while(isdigit(name[length - 1]))
    while(length > 0 and (isdigit(name[length - 1]) or (name[length - 1] == '_') or isspace(name[length - 1])))
    {
        length--;
    }
    std::string _name = name.substr(0, length);
    std::transform(_name.begin(), _name.end(), _name.begin(), [](unsigned char c){ return std::tolower(c); });
    QString filename = getIconDir().canonicalPath() + "/" + QString::fromStdString(_name + ".png");
    return QDir(filename).canonicalPath();
}

void QTPlotframe::VelocityRange::include(double vx, double vy)
{
    min = std::min({min, vx, vy});
    max = std::max({max, vx, vy});
}

void QTPlotframe::update(const std::vector<double>& state, const std::vector<double>& trajectory)
{
    history_.append(state, trajectory);
    renderFrame(RenderMode::Append);
}

// QCustomPlot takes QVector data. Copy only the samples being drawn.
static QVector<double> plotSamples(const std::vector<double>& values, int first, int end,
                                   int stride = 1, const std::vector<int>& breaks = {})
{
    if(stride == 1)
    {
        QVector<double> result(end - first);
        std::copy(values.begin() + first, values.begin() + end, result.begin());
        return result;
    }

    QVector<double> result;
    result.reserve((end - first) / stride + 2);
    // Keep both ends of each continuous segment, even when skipping intermediate points.
    const auto addSegment = [&](int begin, int stop) {
        if(begin >= stop)
            return;
        const int last = stop - 1;
        for(int i = begin; i < last; i += std::min(stride, last - i))
            result.append(values[i]);
        result.append(values[last]);
    };
    for(int gap : breaks)
    {
        if(gap >= end)
            break;
        if(gap < first)
            continue;
        addSegment(first, gap);
        result.append(values[gap]);
        first = gap + 1;
    }
    addSegment(first, end);
    return result;
}

void QTPlotframe::renderFrame(RenderMode mode)
{
    if(mode != RenderMode::Append)
    {
        cancelBodyDrag();
        syncBodyItems(followNumber());
    }
    const int frame = history_.index();
    const double r = imageRadius();
    for(size_t i = 0; i < displayed_bodies_->size(); ++i)
    {
        const auto& track = *displayed_bodies_->at(i);
        const int j = frame - track.first_frame;
        const auto* change = history_.pendingValue(track.number);
        placeImage(pixmaps_items_[i], change ? change->getX() : track.x.at(j),
                   change ? change->getY() : track.y.at(j), r);
    }
    updateDayLabel();
    if(follow_index_ != -1)
        followObject();
    drawHistory(mode);
}

void QTPlotframe::drawHistory(RenderMode mode)
{
    scrub_detail_timer_.stop();
    constexpr int previewPoints = 2048;
    const auto sampleStride = [mode](int count) {
        if(mode != RenderMode::Preview || count <= previewPoints)
            return 1;
        return 1 + (count - 2) / (previewPoints - 1); // Round up and keep room for both endpoints.
    };
    const auto priority = mode == RenderMode::Preview ? QCustomPlot::rpQueuedReplot : QCustomPlot::rpRefreshHint;
    const int frame = history_.index();
    const auto& days = history_.days();
    history_sampled_ = false;
    for(size_t i = 0; i < displayed_bodies_->size(); ++i)
    {
        const auto& track = *displayed_bodies_->at(i);
        const int j = frame - track.first_frame;
        auto* graph = velocity_plots_[i];
        auto* curve = line_curves_[i];
        auto& range = velocity_ranges_[i];
        const int end = track.trail_ends.at(j);
        if(mode == RenderMode::Append)
        {
            const int start = track.trail_ends.at(j - 1);
            graph->graph(0)->addData(days.at(frame), track.vx.at(j));
            graph->graph(1)->addData(days.at(frame), track.vy.at(j));
            curve->addData(plotSamples(track.trail_x, start, end), plotSamples(track.trail_y, start, end));
            range.include(track.vx.at(j), track.vy.at(j));
        }
        else
        {
            const int velocityStride = sampleStride(j + 1);
            const int trailStride = sampleStride(end);
            const auto time = plotSamples(days, track.first_frame, frame + 1, velocityStride);
            auto vx = plotSamples(track.vx, 0, j + 1, velocityStride);
            auto vy = plotSamples(track.vy, 0, j + 1, velocityStride);
            if(const auto* change = history_.pendingValue(track.number))
            {
                vx.last() = change->getVx();
                vy.last() = change->getVy();
            }
            graph->graph(0)->setData(time, vx, true);
            graph->graph(1)->setData(time, vy, true);
            range = {};
            for(int k = 0; k < vx.size(); ++k)
                range.include(vx.at(k), vy.at(k));
            curve->setData(plotSamples(track.trail_x, 0, end, trailStride, track.trail_breaks),
                           plotSamples(track.trail_y, 0, end, trailStride, track.trail_breaks));
            if(curve->dataCount() < end || graph->graph(0)->dataCount() < j + 1)
                history_sampled_ = true;
        }
        if(range.min == range.max)
            graph->yAxis->setRange(range.min, 1., Qt::AlignCenter);
        else
            graph->yAxis->setRange(range.min, range.max);
        graph->xAxis->setRange(0., days.at(frame) > 0. ? days.at(frame) : 1.);
        graph->replot(priority);
    }
    plot_->replot(priority);
}

void QTPlotframe::updateDayLabel()
{
    const auto& days = history_.days();
    const long day = days.empty() ? 0 : static_cast<long>(days.at(history_.index()));
    QString label = tr("Day %1").arg(day);
    if(history_.hasEdits())
        label += '\n' + tr("Body edits pending");
    day_label_->setText(label);
}

void QTPlotframe::changeEvent(QEvent* event)
{
    QFrame::changeEvent(event);
    if(event->type() == QEvent::LanguageChange)
    {
        updateDayLabel();
        for(size_t i = 0; i < body_labels_.size(); ++i)
            body_labels_[i]->setText(QTObjectBox::displayName(QString::fromStdString(names_[i])));
        plot_->replot(QCustomPlot::rpQueuedReplot);
    }
}

double QTPlotframe::getKeplerArea()
{
    return history_.sweptArea() / 1e6;
}

void QTPlotframe::showTrajectoryLines(bool show)
{
    auto linestyle = QCPCurve::lsNone;
    if(show)
    {
        linestyle = QCPCurve::lsLine;
    }
    for(auto* curve : line_curves_)
    {
        curve->setLineStyle(linestyle);
    }
}

void QTPlotframe::useDarkmode(bool darkmode)
{
    darkmode_ = darkmode;
    setAllColors();
    plot_->replot(QCustomPlot::rpQueuedReplot);
    for(auto* plot : velocity_plots_)
        plot->replot(QCustomPlot::rpQueuedReplot);
}

void QTPlotframe::clearBodyItems()
{
    icons_.clear();
    names_.clear();
    velocity_ranges_.clear();
    line_curves_.clear();
    for(int i = plot_->itemCount() - 1; i >= 0; --i)
    {
        if(plot_->item(i) != day_label_)   // day_label_ muss bleiben
        {
            plot_->removeItem(plot_->item(i));
        }
    }
    plot_->clearPlottables();
    velocity_plots_.clear();  // the velocity panel owns these widgets
    pixmaps_items_.clear();
    body_labels_.clear();
}

QSizeF QTPlotframe::minimumViewSize() const
{
    // At maximum zoom the shorter axis spans four radii. Use the same metres per pixel on both axes.
    const double min_span = 4. * min_radius_;
    if(last_inner_size_.isEmpty())
        return QSizeF(min_span, min_span);
    const double short_side = std::min(last_inner_size_.width(), last_inner_size_.height());
    return last_inner_size_ * (min_span / short_side);
}

void QTPlotframe::onXRangeChanged(const QCPRange& range)
{
    QCPRange boundedRange = range;
    const double min_range = minimumViewSize().width();

    if(boundedRange.size() < min_range)
    {
        boundedRange.lower = boundedRange.center() - min_range / 2.;
        boundedRange.upper = boundedRange.lower + min_range;
    }
    plot_->xAxis->setRange(boundedRange);
    plot_->xAxis2->setRange(boundedRange);
    updateImageSizes();
}

void QTPlotframe::onYRangeChanged(const QCPRange& range)
{
    QCPRange boundedRange = range;
    const double min_range = minimumViewSize().height();

    if(boundedRange.size() < min_range)
    {
        boundedRange.lower = boundedRange.center() - min_range / 2.;
        boundedRange.upper = boundedRange.lower + min_range;
    }
    plot_->yAxis->setRange(boundedRange);
    plot_->yAxis2->setRange(boundedRange);
    updateImageSizes();
}

QCustomPlot* QTPlotframe::getPlot()
{
    return plot_;
}

const std::vector<QCustomPlot*>& QTPlotframe::getVelocityPlots()
{
    return velocity_plots_;
}

void QTPlotframe::setAllColors()
{
    const QColor background = darkmode_ ? QColor("#151b24") : QColor(Qt::white);
    const QColor foreground = darkmode_ ? QColor("#d7e1ef") : QColor(Qt::black);
    const QColor grid = darkmode_ ? QColor("#49586c") : QColor(200, 200, 200);
    const QColor vx = darkmode_ ? QColor("#78b9ff") : QColor(Qt::blue);
    const QColor vy = darkmode_ ? QColor("#ff8389") : QColor(Qt::red);

    auto stylePlot = [&](QCustomPlot* plot) {
        plot->setBackground(background);
        for(auto* axis : plot->axisRect()->axes())
        {
            axis->setTickLabelColor(foreground);
            axis->setLabelColor(foreground);
            axis->setBasePen(QPen(foreground));
            axis->setTickPen(QPen(foreground));
            axis->setSubTickPen(QPen(foreground));
            axis->grid()->setPen(QPen(grid, 0, Qt::DotLine));
            axis->grid()->setZeroLinePen(QPen(grid, 0));
        }
    };
    stylePlot(plot_);
    day_label_->setColor(foreground);
    day_label_->setPen(QPen(foreground));
    day_label_->setBrush(QBrush(background));
    for(auto* plot : velocity_plots_)
    {
        stylePlot(plot);
        plot->graph(0)->setPen(QPen(vx));
        plot->graph(1)->setPen(QPen(vy));
    }
}

QCPItemPixmap* QTPlotframe::setUpPixmapItem(const QPixmap& icon, const std::string& name)
{
    auto *pixitem = new QCPItemPixmap(plot_);
    pixitem->setPixmap(icon);
    pixitem->setScaled(true, Qt::IgnoreAspectRatio);
    pixitem->setSelectable(false);
    // pixitem->setScaled(true);

    // add the text label at the top:
    QCPItemText *label = new QCPItemText(plot_);
    label->setColor(Qt::white);
    label->position->setParentAnchor(pixitem->top);
    label->position->setCoords(0, -10); // move 10 pixels to the top from bracket center anchor
    label->setPositionAlignment(Qt::AlignBottom|Qt::AlignHCenter);
    label->setText(QTObjectBox::displayName(QString::fromStdString(name)));
    body_labels_.push_back(label);
    label->setFont(QFont(font().family(), 14));
    label->setSelectable(false);
    return pixitem;
}

QDir QTPlotframe::getIconDir()
{
    QDir directory = QCoreApplication::applicationDirPath();
    directory.cd("../icons/");
    return directory;
}

const std::vector<std::string>& QTPlotframe::getNames()
{
    return names_;
}

void QTPlotframe::followObject()   // ersetzt die Version von vorhin
{
    const auto& track = *displayed_bodies_->at(follow_index_);
    const int idx = history_.index() - track.first_frame;
    const double half_width  = plot_->xAxis->range().size() / 2.;
    const double half_height = plot_->yAxis->range().size() / 2.;
    const auto* change = history_.pendingValue(track.number);
    const double cx = change ? change->getX() : track.x.at(idx);
    const double cy = change ? change->getY() : track.y.at(idx);
    plot_->xAxis->setRange(cx - half_width,  cx + half_width);
    plot_->yAxis->setRange(cy - half_height, cy + half_height);
}

void QTPlotframe::setFollowIndex(int index)
{
    if(index < 0 || !displayed_bodies_ || static_cast<size_t>(index) >= displayed_bodies_->size())
    {
        follow_index_ = -1;
        return;
    }
    follow_index_ = index;
    auto_fit_ = false;
    followObject();
    plot_->replot(QCustomPlot::rpQueuedReplot);
}

int QTPlotframe::followNumber() const
{
    return follow_index_ < 0 ? -1 : displayed_bodies_->at(follow_index_)->number;
}

void QTPlotframe::toggleGrid()
{
    bool visible = not plot_->xAxis->grid()->visible();
    plot_->xAxis->grid()->setVisible(visible);
    plot_->yAxis->grid()->setVisible(visible);
}

void QTPlotframe::setGridVisible()
{
    plot_->xAxis->grid()->setVisible(true);
    plot_->yAxis->grid()->setVisible(true);
}

void QTPlotframe::zoom(double factor)
{
    cancelBodyDrag();
    auto_fit_ = false;
    double x_center = plot_->xAxis->range().center();
    double x_size = plot_->xAxis->range().size() * factor;
    plot_->xAxis->setRange(x_center-x_size / 2.0, x_center+x_size / 2.0);

    double y_center = plot_->yAxis->range().center();
    double y_size = plot_->yAxis->range().size() * factor;
    plot_->yAxis->setRange(y_center-y_size / 2.0, y_center+y_size / 2.0);

    plot_->replot();
}

void QTPlotframe::move(double x_factor, double y_factor)
{
    cancelBodyDrag();
    auto_fit_ = false;
    double x_shift = plot_->xAxis->range().size() * x_factor;
    double y_shift = plot_->yAxis->range().size() * y_factor;
    plot_->xAxis->setRange(plot_->xAxis->range().lower + x_shift, plot_->xAxis->range().upper + x_shift);
    plot_->yAxis->setRange(plot_->yAxis->range().lower + y_shift, plot_->yAxis->range().upper + y_shift);
    plot_->replot();
}

int QTPlotframe::bodyAt(const QPoint& pixel) const
{
    if(!plot_->axisRect()->rect().contains(pixel) ||
       day_label_->selectTest(pixel, false) < plot_->selectionTolerance())
        return -1;

    int nearest = -1;
    double best = std::numeric_limits<double>::infinity();
    for(size_t i = 0; i < pixmaps_items_.size(); ++i)
    {
        const auto* icon = pixmaps_items_[i];
        const QRectF bounds(icon->topLeft->pixelPosition(), icon->bottomRight->pixelPosition());
        if(!bounds.normalized().adjusted(-3, -3, 3, 3).contains(pixel))
            continue;
        const QPointF delta = bounds.center() - pixel;
        const double distance = QPointF::dotProduct(delta, delta);
        if(distance <= best) // The last icon is on top in an exact tie.
        {
            nearest = static_cast<int>(i);
            best = distance;
        }
    }
    return nearest;
}

QPointF QTPlotframe::dragPosition(const QPoint& pixel) const
{
    auto coordinate = [](QCPAxis* axis, int from, int to, double original) {
        if(from == to)
            return original;
        const double limit = BodyNumberInput::positionLimit;
        const double delta = axis->pixelToCoord(to) - axis->pixelToCoord(from);
        return QString::number(std::clamp(original + delta, -limit, limit),
                               'e', BodyNumberInput::decimalsShown).toDouble();
    };
    const auto& drag = *body_drag_;
    return {coordinate(plot_->xAxis, drag.press.x(), pixel.x(), drag.origin.x()),
            coordinate(plot_->yAxis, drag.press.y(), pixel.y(), drag.origin.y())};
}

void QTPlotframe::cancelBodyDrag()
{
    if(!body_drag_)
        return;
    if(body_drag_->moving)
    {
        const auto origin = body_drag_->origin;
        placeImage(pixmaps_items_[body_drag_->index], origin.x(), origin.y(), imageRadius());
        plot_->replot(QCustomPlot::rpQueuedReplot);
    }
    body_drag_.reset();
    plot_->unsetCursor();
}

bool QTPlotframe::handleBodyMouse(QMouseEvent* event)
{
    const QPoint pixel = event->pos();
    if(event->type() == QEvent::MouseButtonPress)
    {
        if(event->button() != Qt::LeftButton)
            return false;
        emit beforeBodyPick();
        if(incomplete_row_)
            return false;
        const int i = bodyAt(pixel);
        if(i < 0)
            return false; // QCustomPlot handles panning and the day label.
        const auto body = history_.objects().at(i);
        body_drag_ = BodyDrag{i, pixel, {body.getX(), body.getY()}};
        return true;
    }
    if(event->type() == QEvent::MouseMove && !event->buttons())
    {
        if(body_drag_)
            cancelBodyDrag();
        const auto cursor = !incomplete_row_ && bodyAt(pixel) >= 0 ? Qt::OpenHandCursor : Qt::ArrowCursor;
        if(plot_->cursor().shape() != cursor)
            plot_->setCursor(cursor);
    }
    if(!body_drag_)
        return false;

    const bool release = event->type() == QEvent::MouseButtonRelease;
    if(release && event->button() != Qt::LeftButton)
        return true;
    if(!body_drag_->moving &&
       (pixel - body_drag_->press).manhattanLength() >= QApplication::startDragDistance())
    {
        body_drag_->moving = true;
        plot_->setCursor(Qt::ClosedHandCursor);
    }
    if(release)
    {
        if(body_drag_->moving)
            dropBody(pixel);
        else
            cancelBodyDrag();
    }
    else if(body_drag_->moving)
    {
        const QPointF position = dragPosition(pixel);
        placeImage(pixmaps_items_[body_drag_->index], position.x(), position.y(), imageRadius());
        plot_->replot(QCustomPlot::rpQueuedReplot);
    }
    return true;
}

void QTPlotframe::dropBody(const QPoint& pixel)
{
    const int index = body_drag_->index;
    const int number = displayed_bodies_->at(index)->number;
    const QPointF origin = body_drag_->origin;
    const QPointF position = dragPosition(pixel);
    cancelBodyDrag();
    if(!plot_->axisRect()->rect().contains(pixel) ||
       (position.x() == origin.x() && position.y() == origin.y()))
        return;

    const auto objects = history_.objects();
    for(size_t i = 0; i < objects.size(); ++i)
    {
        if(static_cast<int>(i) != index && objects[i].getX() == position.x() && objects[i].getY() == position.y())
        {
            QToolTip::showText(plot_->mapToGlobal(pixel), tr("Another body is already at this position."), plot_);
            return;
        }
    }
    auto_fit_ = false;
    emit bodyDropped(number, position);
}

bool QTPlotframe::eventFilter(QObject* obj, QEvent* event)
{
    if(obj == plot_)
    {
        if(event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseMove ||
           event->type() == QEvent::MouseButtonRelease)
        {
            if(handleBodyMouse(static_cast<QMouseEvent*>(event)))
                return true;
        }
        else if(body_drag_ && event->type() == QEvent::KeyPress &&
                static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape)
        {
            cancelBodyDrag();
            return true;
        }
        else if(body_drag_ && (event->type() == QEvent::UngrabMouse || event->type() == QEvent::FocusOut ||
                              event->type() == QEvent::WindowDeactivate || event->type() == QEvent::Hide))
            cancelBodyDrag();
        else if(event->type() == QEvent::Resize)
        {
            cancelBodyDrag();
            keepAspectRatio(static_cast<QResizeEvent*>(event)->size());
        }
        else if(body_drag_ && event->type() == QEvent::Wheel)
            return true;
        else if(event->type() == QEvent::Wheel && day_label_->selected())
        {
            auto* wheel = static_cast<QWheelEvent*>(event);
            wheel_accum_ += wheel->angleDelta().y();
            const int notches = static_cast<int>(wheel_accum_ / 120.);  // Touchpads liefern kleine Deltas
            wheel_accum_ -= notches * 120.;
            if(notches != 0)
            {
                const int factor = (wheel->modifiers() & Qt::ControlModifier) ? 10 : 1;
                scrollHistory(-notches * factor);  // Rad nach oben = Zukunft
            }
            return true;   // verhindert den Zoom von QCustomPlot
        }
    }
    return QFrame::eventFilter(obj, event);
}

void QTPlotframe::keepAspectRatio(const QSize& plot_size)
{
    // Der Filter läuft VOR dem resizeEvent von QCustomPlot, daher wird die
    // Größe des Achsenrechtecks aus Plotgröße und festen Margins berechnet.
    const QMargins m = plot_->axisRect()->margins();
    const double w = plot_size.width()  - m.left() - m.right();
    const double h = plot_size.height() - m.top()  - m.bottom();
    if(w <= 0 || h <= 0)
    {
        return;
    }

    double cx = 0., cy = 0., units_per_pixel;
    if(auto_fit_ || last_inner_size_.isEmpty())
    {
        if(initial_dimension_ <= 0.)
        {
            return;
        }
        // Gesamtansicht [-d, d] passt in das kleinere Maß, das andere wird erweitert
        units_per_pixel = 2. * initial_dimension_ / std::min(w, h);
    }
    else
    {
        // Maßstab beibehalten, Ausschnitt um seinen Mittelpunkt anpassen
        const QCPRange xr = plot_->xAxis->range();
        const QCPRange yr = plot_->yAxis->range();
        cx = xr.center();
        cy = yr.center();
        units_per_pixel = std::max(xr.size() / last_inner_size_.width(),
                                   yr.size() / last_inner_size_.height());
    }

    const double x_half = units_per_pixel * w / 2.;
    const double y_half = units_per_pixel * h / 2.;
    // setRange emits rangeChanged immediately, including during a resize.
    last_inner_size_ = QSizeF(w, h);
    plot_->xAxis->setRange(cx - x_half, cx + x_half);
    plot_->yAxis->setRange(cy - y_half, cy + y_half);
    // xAxis2/yAxis2 werden über onX/YRangeChanged mitgezogen
}

void QTPlotframe::resetView()
{
    cancelBodyDrag();
    auto_fit_ = true;
    last_inner_size_ = QSizeF();     // erzwingt die Gesamtansicht in keepAspectRatio
    keepAspectRatio(plot_->size());
    plot_->replot();
}

void QTPlotframe::scrollHistory(int steps_back)
{
    if(history_.lastIndex() < 1)
        return;
    emit historyScrollRequested();  // finish any open table cell before moving its frame
    if(history_.hasEdits() || incomplete_row_)
        return;
    const int before = history_.index();
    history_.seek(before - steps_back);
    if(before != history_.index())
    {
        emit historyScrolled();
        renderFrame(RenderMode::Preview);
        if(history_sampled_)
            scrub_detail_timer_.start();
    }
}

void QTPlotframe::showLatest()
{
    history_.showLatest();
    showSelectedFrame();
}

void QTPlotframe::rewindToStart()
{
    history_.rewindToStart();
    showSelectedFrame();
}

void QTPlotframe::showSelectedFrame()
{
    incomplete_row_ = false;
    emit historyScrolled();
    renderFrame();
}

void QTPlotframe::stageRows(const std::vector<BodyRow>& rows)
{
    history_.stage(rows);
    renderFrame();
}

void QTPlotframe::restoreFrame(const BodyHistory::SavedFrame& saved)
{
    cancelBodyDrag();
    history_.restoreFrame(saved);
    incomplete_row_ = false;
    renderFrame();
}

void QTPlotframe::stagePlaybackMove(int number, const QPointF& position)
{
    // Use the frozen frame at full precision. The live table refreshes less often.
    std::vector<BodyRow> rows;
    for(const auto& track : *history_.roster())
    {
        auto body = track->objectAt(history_.index());
        if(track->number == number)
            body.setPosition({position.x(), position.y()});
        rows.push_back({track->number, std::move(body)});
    }
    history_.stage(rows);
}

void QTPlotframe::showFullHistory()
{
    if(history_sampled_)
        drawHistory(RenderMode::Full);
}

bool QTPlotframe::resumeFromCurrentFrame()
{
    if(!history_.inPast() && !history_.hasEdits())
    {
        showFullHistory();
        return false;
    }
    history_.commit();
    renderFrame();
    return true;
}

double QTPlotframe::imageRadius() const
{
    // Seitenverhältnis ist 1:1 (keepAspectRatio), der kleinere Bereich entspricht dem kleineren Bildschirmmaß
    const double view = std::min(plot_->xAxis->range().size(), plot_->yAxis->range().size());
    return std::max(min_radius_, std::min(image_fraction_ * view, max_radius_));
}

void QTPlotframe::placeImage(QCPItemPixmap* item, double x, double y, double r)
{
    item->topLeft->setCoords(x - r, y + r);
    item->bottomRight->setCoords(x + r, y - r);
}

void QTPlotframe::updateImageSizes()
{
    const double r = imageRadius();
    for(auto* item : pixmaps_items_)
    {
        // Mittelpunkt aus den bisherigen Ecken, die Position selbst bleibt unverändert
        const QPointF c = (item->topLeft->coords() + item->bottomRight->coords()) / 2.;
        placeImage(item, c.x(), c.y(), r);
    }
}
