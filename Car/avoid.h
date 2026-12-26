#ifndef FOLLOWER_FOLLOW_H
#define FOLLOWER_FOLLOW_H
#include <stdint.h>

typedef enum {
    STOP,
    FORWARD,
    REVERSE,
    TURN_LEFT,
    TURN_RIGHT,
    VEER_LEFT,
    VEER_RIGHT
} Motion;

typedef enum { FRONT_WALL, LEFT_EDGE, LEFT_TIMED } Guide;

typedef struct {
    const char *name;
    unsigned duration_ms; /* travel time, or timeout for wall approach */
    Guide guide;
    Motion turn;
    unsigned turn_ms;
} Leg;
extern const Leg route[];
extern const unsigned leg_count;

typedef struct {
    unsigned echo_count, misses;
    int first_echo, second_echo;
} Scan;
typedef struct {
    int first, previous;
    unsigned samples, drops, rises;
} SideTrend;
Motion aim_correction(int low, int high, int middle);
Motion follow_left(SideTrend *t, int mm);
Motion exit_adjustment(int first, int mid, int last);
int confirmed_echo(Scan *s, int raw);
int is_forward_motion(Motion m);
#endif
