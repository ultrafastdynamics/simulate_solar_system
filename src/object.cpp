#include "object.hpp"
#include <utility>

Object::Object(double x, double y, double v_x, double v_y, double mass, std::string name)
: position_(x, y), mass_(mass), name_(std::move(name)), fixed_(isFixedName(name_))
{
    setVelocity({v_x, v_y});
}

bool Object::isFixedName(std::string_view name)
{
    return name.size() >= fixedSuffix.size() && name.substr(name.size() - fixedSuffix.size()) == fixedSuffix;
}

Position Object::getPosition() const
{
    return position_;
}

Position Object::getVelocity() const
{
    return velocity_;
}

double Object::getX() const
{
    return position_.x_;
}

double Object::getY() const
{
    return position_.y_;
}

double Object::getVx() const
{
    return velocity_.x_;
}

double Object::getVy() const
{
    return velocity_.y_;
}

double Object::getMass() const
{
    return mass_;
}

const std::string& Object::getName() const
{
    return name_;
}

void Object::setPosition(const Position& pos)
{
    position_ = pos;
}

void Object::setVelocity(const Position& vel)
{
    // Both solvers advance positions using velocity, including the intermediate RK4 stages.
    if(!fixed_)
        velocity_ = vel;
}

void Object::addPosition(const Position& pos)
{
    position_ += pos;
}

void Object::addVelocity(const Position& vel)
{
    if(!fixed_)
        velocity_ += vel;
}

void Object::setX(double x)
{
    position_.x_ = x;
}

void Object::setY(double y)
{
    position_.y_ = y;
}

void Object::setVx(double v_x)
{
    setVelocity({v_x, velocity_.y_});
}

void Object::setVy(double v_y)
{
    setVelocity({velocity_.x_, v_y});
}
