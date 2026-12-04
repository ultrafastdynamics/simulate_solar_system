#pragma once

#include <vector>
#include "object.hpp"
#include "position.hpp"

Position getForce(const Object& o1, const Object& o2);

class Simulation
{
    public :

    Simulation(const std::vector<Object>& objects);

    virtual ~Simulation() = default;

    void runTillNextSave();

    void setTimestep(double timestep);

    void setTimestepInDays(double timestep);

    void setDaysBetweenSaves(double days);

    const std::vector<Object>& getObjects() const;

    std::vector<double> getState() const;
    void resumeAt(double seconds, double swept_area);
    void restoreState(const std::vector<double>& state);

    // Positionen aller Zeitschritte (ausgedünnt) seit dem letzten runTillNextSave().
    // Flach: pro Sample x0,y0,x1,y1,... in Metern
    const std::vector<double>& getTrajectory() const;

    protected :

    virtual void doTimestep() = 0;

    void calcForces(std::vector<Position>& vec);

    void storeVelocities(std::vector<Position>& vec);

    void storePositions(std::vector<Position>& vec);

    void calculateKepler2();

    std::vector<Object> objects_{};

    double timestep_{1.};

    double current_time_{0.};

    double days_between_saves_{1.};

    int steps_between_saves_{1000};

    double kepler2_area_{0};
    Position kepler2_old_position_planet_{};

    std::vector<double> trajectory_;
};