#pragma once

#include "CWDateTime.h"

class IClockface {

public:
    //virtual void setup(DateTime *dateTime) = 0;
    virtual void setup(CWDateTime *dateTime) = 0;
    virtual void update() = 0;

    // Optional lifecycle hook: rebuild the face without a reboot. Clockfaces
    // that cannot reload in place keep the no-op (returns false), so main.cpp
    // can call it for every clockface (cw-cf-0x01..0x06 included).
    virtual bool reload() { return false; }

};
