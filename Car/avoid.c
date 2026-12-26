#include "config.h"
#include "avoid.h"

#define PANELS(tenths) (PANEL_MS * (tenths) / 10U)

/* Start facing right on the map. Each turn follows the straight leg. */
const Leg route[] = {
    {"01 A WEST",   0U,              FRONT_WALL, TURN_RIGHT, FIRST_RIGHT_MS},
    {"02 A DOWN",   EDGE_TIMEOUT_MS, LEFT_EDGE,  TURN_LEFT,  FIRST_LEFT_MS},
    {"03 A CORNER", PANELS(17),      FRONT_WALL, TURN_RIGHT, RIGHT_90_MS},
    {"04 A DOWN",   EDGE_TIMEOUT_MS, LEFT_EDGE,  TURN_LEFT,  LEFT_90_MS},
    {"05 A BASE",   EDGE_TIMEOUT_MS, LEFT_EDGE,  TURN_LEFT,  LEFT_90_MS},
    {"06 A UP",     PANELS(31),      LEFT_TIMED, TURN_RIGHT, RIGHT_90_MS},
    {"07 B WEST",   PANELS(30),      FRONT_WALL, TURN_RIGHT, RIGHT_90_MS},
    {"08 B DOWN",   EDGE_TIMEOUT_MS, LEFT_EDGE,  TURN_LEFT,  LEFT_90_MS},
    {"09 B BASE",   EDGE_TIMEOUT_MS, LEFT_EDGE,  TURN_LEFT,  LEFT_90_MS},
    {"10 B UP",     FINISH_MS,       LEFT_TIMED, STOP,       0}
};
const unsigned leg_count = sizeof(route) / sizeof(route[0]);
#include <stdlib.h>

int is_forward_motion(Motion m)
{
    return m == FORWARD || m == VEER_LEFT || m == VEER_RIGHT;
}



/* Two agreeing echoes, with a third ping to resolve disagreement.
   0 means pending, -1 means no reliable return. */
int confirmed_echo(Scan *s, int raw)
{
    int first = s->first_echo;
    if (raw <= 0) raw = -1;
    if (!s->echo_count) {
        s->first_echo = raw;
        s->echo_count = 1;
        return 0;
    }
    if (s->echo_count == 2 && s->second_echo > 0 &&
        (first < 0 || abs(raw - s->second_echo) < abs(raw - first)))
        first = s->second_echo;
    if (first > 0 && raw > 0 && abs(raw - first) <= AGREE_MM) {
        s->echo_count = 0;
        return (first + raw) / 2;
    }
    if (s->echo_count == 1 && (raw > 0 || first > 0)) {
        s->second_echo = raw;
        s->echo_count = 2;
        return 0;
    }
    s->echo_count = 0;
    return -1;
}

/* Higher pulse points further left. Turn toward the shorter ray.
   Reject likely edges and reflections from different surfaces. */
Motion aim_correction(int low, int high, int middle)
{
    if (low <= 0 || high <= 0 || middle <= 0 || middle > EDGE_NEAR_MM ||
        abs(low - middle) > middle / 5 || abs(high - middle) > middle / 5 ||
        abs(low + high - 2 * middle) > middle / 10)
        return STOP;
    if (low - high >= ALIGN_DIFF_MM) return TURN_LEFT;
    if (high - low >= ALIGN_DIFF_MM) return TURN_RIGHT;
    return STOP;
}

/* Three confirmed readings at one servo angle, in time order. */
Motion exit_adjustment(int first, int mid, int last)
{
    if (first <= 0 || mid <= 0 || last <= 0 ||
        first > EDGE_NEAR_MM || mid > EDGE_NEAR_MM || last > EDGE_NEAR_MM ||
        abs(first - mid) > 30 || abs(mid - last) > 30) return STOP;
    if (last <= EXIT_GUARD_MM && last <= first) return VEER_RIGHT;
    if (first > mid && mid > last && first - last >= EXIT_CLOSE_MM)
        return VEER_RIGHT;
    if (first < mid && mid < last && last - first >= EXIT_DRIFT_MM &&
        first > EXIT_SCAN_MIN_MM) return VEER_LEFT;
    return STOP;
}

Motion follow_left(SideTrend *t, int mm)
{
    int change = mm - t->previous;
    if (mm <= 0 || mm > EDGE_NEAR_MM || abs(change) > 30)
        t->samples = 0;
    if (mm <= 0 || mm > EDGE_NEAR_MM) return STOP;
    if (!t->samples) {
        t->first = mm;
        t->drops = t->rises = 0;
    } else if (change >= 2) ++t->rises;
    else if (change <= -2) ++t->drops;
    t->previous = mm;
    if (++t->samples < 6) return STOP;
    t->samples = 0;
    if (t->drops >= 3 && t->first - mm >= DRIFT_MM) return VEER_RIGHT;
    if (t->rises >= 3 && mm - t->first >= DRIFT_MM) return VEER_LEFT;
    return STOP;
}
