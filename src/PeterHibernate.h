#pragma once
#include <helpers/ui/DisplayDriver.h>
#include "PeterMesh.h"
#include "PeterLeds.h"

class PeterHibernate {
public:
    static void enter(PeterMesh& mesh, PeterLeds& leds
#ifdef DISPLAY_CLASS
                     , DisplayDriver& display
#endif
    );
};
