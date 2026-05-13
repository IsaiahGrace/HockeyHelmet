#include "stdint.h"

#define RFM95_CS 8
#define RFM95_INT 7
#define RFM95_RST 4
#define RFM95_FREQ 915.0

#define BATTERY_GPIO A9

struct CoachPacket {
    const uint32_t id = 0xDEADBEEF;
};

struct PlayerPacket {
    uint16_t battery;
};
