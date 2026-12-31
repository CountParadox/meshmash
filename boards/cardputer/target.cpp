#include "target.h"

CardputerBoard board;
NoSensors sensors;
NoGps gps;
SPIClass loraSpi(HSPI);   // the display has FSPI to itself
