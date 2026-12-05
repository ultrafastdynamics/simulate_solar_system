#include "ioparser.hpp"
#include "qt_object_box.hpp"
#include "object.hpp"
#include <iostream>
#include <sstream>
#include <QHBoxLayout>
#include <QEvent>
#include <QCoreApplication>
#include <QSignalBlocker>

const std::vector<Object>& QTObjectBox::presets()
{
    static const std::vector<Object> bodies{
        {0, 0, 0, 0, 1.99e30, QT_TRANSLATE_NOOP("BodyNames", "Sun")},
        {4.6e10, 0, 0, 5.8986e4, 3.30e23, QT_TRANSLATE_NOOP("BodyNames", "Mercury")},
        {-1.0890e11, 0, 0, -3.4803e4, 4.87e24, QT_TRANSLATE_NOOP("BodyNames", "Venus")},
        {1.5214e11, 0, 0, 2.929e4, 5.97e24, QT_TRANSLATE_NOOP("BodyNames", "Earth")},
        {1.5252e11, 0, 0, 2.827e4, 7.35e22, QT_TRANSLATE_NOOP("BodyNames", "Moon")},
        {2.493e11, 0, 0, 2.1968e4, 6.42e23, QT_TRANSLATE_NOOP("BodyNames", "Mars")},
        {7.506e11, 0, 0, 1.3534e4, 1.9e27, QT_TRANSLATE_NOOP("BodyNames", "Jupiter")},
        {-1.3576e12, 0, 0, -1.0125e4, 5.68e26, QT_TRANSLATE_NOOP("BodyNames", "Saturn")},
        {-3.0014e12, 0, 0, -6.4973e3, 8.68e25, QT_TRANSLATE_NOOP("BodyNames", "Uranus")},
        {-4.4711e12, 0, 0, -5.4655e3, 1.02e26, QT_TRANSLATE_NOOP("BodyNames", "Neptune")},
        {7.38e12, 0, 0, 3.67e3, 1.3e22, QT_TRANSLATE_NOOP("BodyNames", "Pluto")},
        {1.55e11, 0, 0, 3.33e4, 1.3e3, QT_TRANSLATE_NOOP("BodyNames", "Tesla")},
    };
    return bodies;
}

// Configurations use numbered names such as Sun1 and Sun2 for bodies with the same icon.
static int baseNameLength(const QString& name)
{
    const QLatin1String suffix(Object::fixedSuffix.data());
    int end = name.endsWith(suffix) ? name.size() - suffix.size() : name.size();
    while(end > 0 && (name.at(end - 1).isDigit() || name.at(end - 1) == '_'))
        --end;
    return end;
}

QString QTObjectBox::displayName(const QString& name)
{
    const int end = baseNameLength(name);
    return QCoreApplication::translate("BodyNames", name.left(end).toUtf8().constData()) + name.mid(end);
}

QString QTObjectBox::presetName(const QString& text)
{
    const int end = baseNameLength(text);
    const auto base = text.left(end);
    for(const auto& body : presets())
    {
        const auto key = QString::fromStdString(body.getName());
        if(base == displayName(key))
            return key + text.mid(end);
    }
    return text;
}

BodyNameBox::BodyNameBox()
{
    setEditable(true);
    setCompleter(nullptr);
    addItem(QString(), QString());
    for(const auto& body : QTObjectBox::presets())
    {
        if(body.getName() == "Tesla")
            continue;
        const auto key = QString::fromStdString(body.getName());
        addItem(QTObjectBox::displayName(key), key);
    }
    connect(this, &QComboBox::currentTextChanged, this, &BodyNameBox::readName);
    connect(this, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &BodyNameBox::readName);
    connect(this, QOverload<int>::of(&QComboBox::activated), this, [this](int index) {
        if(!itemData(index).isValid())
            setItemData(index, body_name_); // Custom entries inserted by the setup editor.
    });
}

void BodyNameBox::readName()
{
    // A user-defined name can have the same spelling as a translated preset.
    const bool selected = currentData().isValid() && currentText() == itemText(currentIndex());
    const QString name = selected ? currentData().toString() : QTObjectBox::presetName(currentText());
    if(name != body_name_)
    {
        body_name_ = name;
        emit bodyNameChanged(name);
    }
}

void BodyNameBox::setBodyName(const QString& name)
{
    if(name != body_name_)
    {
        body_name_ = name;
        retranslateUi();
    }
}

void BodyNameBox::changeEvent(QEvent* event)
{
    QComboBox::changeEvent(event);
    if(event->type() == QEvent::LanguageChange)
        retranslateUi();
}

void BodyNameBox::retranslateUi()
{
    // Updating an editable combo emits currentTextChanged, which normally applies preset values.
    const QSignalBlocker blocker(this);
    for(int i = 0; i < count(); ++i)
        setItemText(i, QTObjectBox::displayName(itemData(i).toString()));
    setCurrentIndex(findData(body_name_));
    setEditText(QTObjectBox::displayName(body_name_));
}

QTObjectBox::QTObjectBox(QWidget* parent) : QFrame(parent), grid_(new QHBoxLayout(this))
{
    grid_->setMargin(0);
    grid_->setSpacing(15);
    name_->installEventFilter(this);
    name_->setSizePolicy(QSizePolicy());
    name_->setContentsMargins(0, 0, 0, 0);

    connect(name_, &BodyNameBox::bodyNameChanged, this, &QTObjectBox::fill);

    grid_->addWidget(name_, 0, Qt::AlignLeft); 
    grid_->addWidget(x_, 0, Qt::AlignLeft);
    grid_->addWidget(y_, 0, Qt::AlignLeft);
    grid_->addWidget(v_x_, 0, Qt::AlignLeft);
    grid_->addWidget(v_y_, 0, Qt::AlignLeft);
    grid_->addWidget(mass_, 0, Qt::AlignLeft);
}

Object* QTObjectBox::generateObject()
{
    if(mass_->value() == 0 or name_->bodyName().trimmed().isEmpty())
    {
        return nullptr;
    }
    return new Object(x_->value(), y_->value(), v_x_->value(), v_y_->value(), mass_->value(), name_->bodyName().toStdString());
}

std::string QTObjectBox::to_string() const
{
    std::ostringstream oss;
    std::string separator = " ";
    oss << name_->bodyName().toStdString() << separator
        << x_->value() << separator << y_->value() << separator
        << v_x_->value() << separator << v_y_->value() << separator
        << mass_->value();
    return oss.str();
}

void QTObjectBox::setPosition(const QPointF& position)
{
    x_->setValue(position.x());
    y_->setValue(position.y());
}

void QTObjectBox::fill(const QString& text)
{
    name_->setBodyName(text);
    for(const auto& body : presets())
    {
        if(text != QString::fromStdString(body.getName()))
            continue;
        x_->setValue(body.getX());
        y_->setValue(body.getY());
        v_x_->setValue(body.getVx());
        v_y_->setValue(body.getVy());
        mass_->setValue(body.getMass());
        break;
    }
}

void QTObjectBox::fill_all(std::string content)
{
    std::vector<std::string> tokens = IOParser::split(content, ' ');
    if(tokens.size() != 6){
        std::cerr << "Line could not be parsed to object: " << content << std::endl;
        exit(1);
    }
    name_->setBodyName(QString::fromStdString(tokens[0]));
    x_->setValue(std::stod(tokens[1]));
    y_->setValue(std::stod(tokens[2]));
    v_x_->setValue(std::stod(tokens[3]));
    v_y_->setValue(std::stod(tokens[4]));
    mass_->setValue(std::stod(tokens[5]));
}

bool QTObjectBox::eventFilter(QObject*, QEvent* event)
{
    return event->type() == QEvent::Wheel;
}

QWidget* QTObjectBox::getBox(BoxType p){
    switch(p){
        case NAME:
            return name_;
        case X:
            return x_;
        case Y:
            return y_;
        case V_X:
            return v_x_;
        case V_Y:
            return v_y_;
        case MASS:
            return mass_;
        default:
            return nullptr; 
    }
}
