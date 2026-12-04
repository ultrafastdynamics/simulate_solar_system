#include "qt_box.hpp"
#include <algorithm>
#include <cmath>
#include <QEvent>

QTBox::QTBox(double start, uint decimals, double min, double max, QWidget* parent)
    : QScienceSpinBox(parent), input_(new BodyNumberInput(min, max, this))
{
    installEventFilter(this);
    setDecimals(decimals);
    setMinimum(min);
    setMaximum(max);
    setValue(start);
    lineEdit()->setValidator(input_);
    setButtonSymbols(QAbstractSpinBox::NoButtons);
    setSizePolicy(QSizePolicy());
}

bool QTBox::eventFilter(QObject*, QEvent* event)
{
    return event->type() == QEvent::Wheel;
}

BodyNumberInput::BodyNumberInput(double minimum, double maximum, QWidget* editor)
    : QDoubleValidator(editor), minimum_(minimum), maximum_(maximum)
{
    auto numbers = editor->locale();
    numbers.setNumberOptions(QLocale::RejectGroupSeparator | QLocale::OmitGroupSeparator);
    setLocale(numbers);
    setNotation(QDoubleValidator::ScientificNotation);
}

QString BodyNumberInput::localized(QString text) const
{
    text.replace('.', locale().decimalPoint());
    return text.replace('e', locale().exponential(), Qt::CaseInsensitive);
}

QValidator::State BodyNumberInput::validate(QString& text, int& pos) const
{
    auto input = localized(text);
    const auto state = QDoubleValidator::validate(input, pos);
    if(state == Acceptable)
        return state;

    // Qt reports numeric overflow as infinity with ok == false (e.g. 1e999).
    bool ok;
    const double number = locale().toDouble(input, &ok);
    return !ok && std::isinf(number) ? Acceptable : state;
}

double BodyNumberInput::boundedValue(const QString& text) const
{
    return std::clamp(locale().toDouble(localized(text)), minimum_, maximum_);
}

QString BodyNumberInput::boundedMotionText(const QString& text) const
{
    return QString::number(boundedValue(text), 'e', decimalsShown);
}

QValidator::State QTBox::validate(QString& text, int& pos) const
{
    return input_->validate(text, pos);
}

double QTBox::valueFromText(const QString& text) const
{
    return input_->boundedValue(text);
}

MotionBox::MotionBox(double limit) : QTBox(0., BodyNumberInput::decimalsShown, -limit, limit)
{
}

double MotionBox::valueFromText(const QString& text) const
{
    return input_->boundedMotionText(text).toDouble();
}
