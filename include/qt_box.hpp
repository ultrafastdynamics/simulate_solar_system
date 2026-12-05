#pragma once

#include "qscience_spin_box.hpp"

class QEvent;
class QObject;
class QWidget;

class BodyNumberInput;

class QTBox : public QScienceSpinBox
{
    Q_OBJECT

    public:
    QTBox(double start, uint decimals, double min, double max, QWidget* parent = nullptr);

    double valueFromText(const QString& text) const override;

    protected:
    QValidator::State validate(QString& text, int& pos) const override;
    BodyNumberInput* input_;

    private:
    bool eventFilter(QObject *obj, QEvent* event);
};

// Validate the number's syntax while typing. Apply the field's limit to the complete number.
class BodyNumberInput : public QDoubleValidator
{
public:
    static constexpr int decimalsShown = 4;
    static constexpr double positionLimit = 9.9999e14;
    static constexpr double velocityLimit = 9.9999e12;
    static constexpr double massLimit = 9.999e35;

    BodyNumberInput(double minimum, double maximum, QWidget* editor);
    double maximum() const { return maximum_; }
    State validate(QString& text, int& pos) const override;
    double boundedValue(const QString& text) const;
    QString boundedMotionText(const QString& text) const;

private:
    QString localized(QString text) const;
    double minimum_;
    double maximum_;
};

class MotionBox : public QTBox
{
public:
    explicit MotionBox(double limit);

protected:
    double valueFromText(const QString& text) const override;
};

class MassBox : public QTBox
{
public:
    MassBox();
    void unlockNegativeMasses();
};
