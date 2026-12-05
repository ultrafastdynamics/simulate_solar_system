#pragma once

#include <string>
#include "object.hpp"
#include <vector>
#include <QFrame>
#include <utility>

#include <QComboBox>
#include "qt_box.hpp"

// class QTBox;
class QHBoxLayout;
// class QComboBox;
class Object;

// The line edit shows a localized preset; the simulation and config files use its original name.
class BodyNameBox : public QComboBox
{
    Q_OBJECT
public:
    BodyNameBox();
    const QString& bodyName() const { return body_name_; }
    void setBodyName(const QString& name);

signals:
    void bodyNameChanged(const QString& name);

private:
    void readName();
    void changeEvent(QEvent* event) override;
    void retranslateUi();
    QString body_name_;
};

class QTObjectBox : public QFrame
{
    Q_OBJECT

    public :

    QTObjectBox(QWidget* parent = nullptr);

    static QString displayName(const QString& name);
    static QString presetName(const QString& text);
    static const std::vector<Object>& presets();
    void fill(const QString& name);
    void setPosition(const QPointF& position);
    void unlockNegativeMasses() { mass_->unlockNegativeMasses(); }

    void fill_all(std::string content);

    //returns nullptr if invalid object is generated
    Object* generateObject();

    //! parses the entries to a single line
    std::string to_string() const;
    
    enum BoxType{NAME, X, Y, V_X, V_Y, MASS};

    QWidget* getBox(BoxType t);

    private :

    bool eventFilter(QObject *obj, QEvent* event);

    BodyNameBox* name_{new BodyNameBox()};

    MotionBox* x_{new MotionBox(BodyNumberInput::positionLimit)};
    MotionBox* y_{new MotionBox(BodyNumberInput::positionLimit)};
    MotionBox* v_x_{new MotionBox(BodyNumberInput::velocityLimit)};
    MotionBox* v_y_{new MotionBox(BodyNumberInput::velocityLimit)};
    MassBox* mass_{new MassBox()};

    QHBoxLayout* grid_{};
};
