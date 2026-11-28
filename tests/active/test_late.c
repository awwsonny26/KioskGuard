#include "imu_cycle.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    uint8_t prior[14];
    memset(prior, 0xab, sizeof prior);
    ImuCycle bus = {.phase = BUS_IDLE, .need = sizeof prior};
    imu_frame(&bus, prior, sizeof prior);
    assert(bus.count == 0);
    puts("idle: late 14-byte frame ignored");
    bus.phase = READ_BYTES;
    imu_frame(&bus, prior, 1);
    assert(bus.count == 0);
    imu_frame(&bus, prior, sizeof prior);
    assert(bus.count == sizeof prior && !memcmp(prior, bus.payload, sizeof prior));
    puts("replacement READ_BYTES: same-length stale frame accepted under direct delayed delivery; no transaction ID");
    return 0;
}
