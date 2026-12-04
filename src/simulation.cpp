#include "simulation.hpp"
#include <cmath>
#include <algorithm>
#include <cassert>
#include <stdexcept>

#define _USE_MATH_DEFINES

static const double g_constant = 6.674e-11;
static const double seconds_per_day = 86400;

Position getForce(const Object& o1, const Object& o2)
{
    double x_diff = o2.getX() - o1.getX();
    double y_diff = o2.getY() - o1.getY();
    double r_squared = x_diff * x_diff + y_diff * y_diff;
    if(r_squared == 0.)
    {
        return Position(0, 0);
    }
    double r = std::sqrt(r_squared);
    double force = g_constant * o1.getMass() * o2.getMass() / r_squared;
    return Position(force * x_diff / r, force * y_diff / r);
}

Simulation::Simulation(const std::vector<Object>& objects)
    : objects_(objects)
{
}

static const int max_trajectory_points_per_save = 25;

void Simulation::runTillNextSave()
{
    kepler2_area_ = 0;
    trajectory_.clear();
    const int stride = std::max(steps_between_saves_ / max_trajectory_points_per_save, 1);
    for(int i = 0; i < steps_between_saves_; i++)
    {
        doTimestep();
        calculateKepler2();
        current_time_ += timestep_;
        // Der letzte Schritt wird immer aufgenommen, damit die Linie am Planeten endet
        if((i + 1) % stride == 0 || i == steps_between_saves_ - 1)
        {
            for(const auto& o : objects_)
            {
                trajectory_.push_back(o.getX());
                trajectory_.push_back(o.getY());
            }
        }
    }
}

const std::vector<double>& Simulation::getTrajectory() const
{
    return trajectory_;
}

void Simulation::setTimestep(double timestep)
{
    timestep_ = timestep;
    steps_between_saves_ = std::max(static_cast<int>(days_between_saves_ * seconds_per_day / timestep_), 1);
}

void Simulation::setTimestepInDays(double timestep)
{
    setTimestep(timestep * seconds_per_day);
}

void Simulation::setDaysBetweenSaves(double days)
{
    days_between_saves_ = days;
    steps_between_saves_ = std::max(static_cast<int>(days_between_saves_ * seconds_per_day / timestep_), 1);
}

const std::vector<Object>& Simulation::getObjects() const
{
    return objects_;
}

std::vector<double> Simulation::getState() const
{
    std::vector<double> state;
    state.push_back(current_time_);
    state.push_back(kepler2_area_);
    for(auto& o : objects_)
    {
        state.push_back(o.getX());
        state.push_back(o.getY());
        state.push_back(o.getVx());
        state.push_back(o.getVy());
    }
    return state;
}

void Simulation::restoreState(const std::vector<double>& state)
{
    if(state.size() != 2 + 4 * objects_.size())
        throw std::invalid_argument("Saved state does not match the simulation body count");

    for(size_t i = 0; i < objects_.size(); ++i)
    {
        const size_t offset = 2 + 4 * i;
        objects_[i].setPosition({state[offset], state[offset + 1]});
        objects_[i].setVelocity({state[offset + 2], state[offset + 3]});
    }
    resumeAt(state[0], state[1]);
}

void Simulation::resumeAt(double seconds, double swept_area)
{
    current_time_ = seconds;
    kepler2_area_ = swept_area;
    if(objects_.size() >= 2)
        kepler2_old_position_planet_ = objects_[1].getPosition();
    trajectory_.clear();
}

void Simulation::calcForces(std::vector<Position>& vec)
{
    assert(vec.size() == objects_.size());
    std::fill(vec.begin(), vec.end(), Position(0., 0.));
    for(size_t i = 0; i < objects_.size(); i++)
    {
        for(size_t j = i + 1; j < objects_.size(); j++)
        {
            auto force = getForce(objects_[i], objects_[j]);
            vec[i] += force;
            vec[j] -= force;
        }
    }
}

void Simulation::storeVelocities(std::vector<Position>& vec)
{
    assert(vec.size() == objects_.size());
    for(size_t i = 0; i < objects_.size(); i++)
    {
        vec[i] = objects_[i].getVelocity();
    }
}

void Simulation::storePositions(std::vector<Position>& vec)
{
    assert(vec.size() == objects_.size());
    for(size_t i = 0; i < objects_.size(); i++)
    {
        vec[i] = objects_[i].getPosition();
    }
}

void Simulation::calculateKepler2(){
    if(objects_.size()<2){
        return;
    }
    if(current_time_ > 0.){
        double distance = objects_[0].getPosition().distanceTo(objects_[1].getPosition());
        double distance_planet = objects_[1].getPosition().distanceTo(kepler2_old_position_planet_);
        kepler2_area_ += 0.5*distance*distance_planet;
    }
    kepler2_old_position_planet_= objects_[1].getPosition();
}