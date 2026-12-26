#include "stm32f10x.h"
#include "config.h"
#include "avoid.h"
#include "display.h"
#include <stdlib.h>


/* Watch these in Keil while testing the route. */
volatile int left_mm = -1, center_mm = -1, right_mm = -1;
volatile Motion motion = STOP;

#define TRIG (1U << 5)
#define ECHO (1U << 4)

void wait_us(unsigned us)
{
    uint16_t start = TIM2->CNT;
    while ((uint16_t)(TIM2->CNT - start) < us) {}
}

static void wait_ms(unsigned ms)
{
    while (ms--) wait_us(1000);
}

static void hardware_init(void)
{
    unsigned timer_hz;
    SystemCoreClockUpdate();
    /* SystemInit uses APB1 /2 at 72 MHz, or /1 on the HSI fallback.
       The timer clock equals the core clock in both cases. */
    timer_hz = SystemCoreClock;
    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN | RCC_APB2ENR_AFIOEN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN | RCC_APB1ENR_TIM3EN | RCC_APB1ENR_TIM4EN;
    AFIO->MAPR = AFIO_MAPR_SWJ_CFG_JTAGDISABLE; /* Release PB4, retain SWD. */

    GPIOB->BRR = 0xF300U | TRIG;
    /* PB0 servo AF, PB4 input with pull, PB5 TRIG output. */
#if USE_CS10DA
    GPIOB->BSRR = ECHO;
    AFIO->EXTICR[1] = AFIO_EXTICR2_EXTI4_PB;
    EXTI->FTSR |= ECHO;
    EXTI->EMR |= ECHO;
#else
    GPIOB->BRR = ECHO;
#endif
    GPIOB->CRL = (GPIOB->CRL & ~0x00FF000FU) | 0x0028000BU;
    /* PB8/9 PWM, PB12..15 direction outputs. Leave PB10/11 untouched. */
    GPIOB->CRH = (GPIOB->CRH & 0x0000FF00U) | 0x222200BBU;

    TIM2->PSC = timer_hz / 1000000U - 1;
    TIM2->ARR = 65535;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->CR1 = TIM_CR1_CEN;

    TIM3->PSC = TIM2->PSC;
    TIM3->ARR = 19999; /* 50 Hz servo */
    TIM3->CCR3 = SERVO_CENTER_US;
    TIM3->CCMR2 = TIM_CCMR2_OC3M_2 | TIM_CCMR2_OC3M_1 | TIM_CCMR2_OC3PE;
    TIM3->CCER = TIM_CCER_CC3E;
    TIM3->EGR = TIM_EGR_UG;
    TIM3->CR1 = TIM_CR1_CEN;

    TIM4->PSC = 0;
    TIM4->ARR = timer_hz / 80000U - 1U;
    /* PWM2, active high: preload OFF before connecting either channel. */
    TIM4->CCR3 = TIM4->CCR4 = TIM4->ARR + 1U;
    TIM4->CCMR2 = TIM_CCMR2_OC3M_2 | TIM_CCMR2_OC3M_1 | TIM_CCMR2_OC3M_0 | TIM_CCMR2_OC3PE |
                  TIM_CCMR2_OC4M_2 | TIM_CCMR2_OC4M_1 | TIM_CCMR2_OC4M_0 | TIM_CCMR2_OC4PE;
    TIM4->EGR = TIM_EGR_UG;
    TIM4->CCER = TIM_CCER_CC3E | TIM_CCER_CC4E;
    TIM4->CR1 = TIM_CR1_CEN;
}

static int range_mm(void)
{
    uint16_t start;
#if USE_CS10DA
    unsigned i;
    int mm;
    EXTI->PR = ECHO;
    start = TIM2->CNT;
    for (i = 0; i < 8; ++i) {
        GPIOB->BSRR = TRIG;
        wait_us(12);
        GPIOB->BRR = TRIG;
        wait_us(12);
    }
    while (!(EXTI->PR & ECHO))
        if ((uint16_t)(TIM2->CNT - start) >= 10000) return -1;
    mm = (uint16_t)(TIM2->CNT - start) * 17 / 100 - 50;
    return mm > 0 ? mm : -1;
#else
    if (GPIOB->IDR & ECHO) return -1;
    GPIOB->BSRR = TRIG;
    wait_us(12);
    GPIOB->BRR = TRIG;
    start = TIM2->CNT;
    while (!(GPIOB->IDR & ECHO))
        if ((uint16_t)(TIM2->CNT - start) >= 10000) return -1;
    start = TIM2->CNT;
    while (GPIOB->IDR & ECHO)
        if ((uint16_t)(TIM2->CNT - start) >= 10000) return -1;
    return ((uint16_t)(TIM2->CNT - start) * 343 + 1000) / 2000;
#endif
}

static void wheels(int left, int right)
{
    unsigned pins = 0;
    unsigned period = TIM4->ARR + 1U;
    int straight = left > 0 && right == left;
    left *= LEFT_FORWARD_SIGN;
    right *= RIGHT_FORWARD_SIGN;
    if (right > 0) pins |= 1U << 12;
    if (right < 0) pins |= 1U << 13;
    if (left > 0) pins |= 1U << 14;
    if (left < 0) pins |= 1U << 15;
    GPIOB->BSRR = pins | ((0xF000U ^ pins) << 16);
    if (straight) {
        TIM4->CCR3 = (period * RIGHT_CRUISE_TICKS + 450U) / 900U;
        TIM4->CCR4 = (period * LEFT_CRUISE_TICKS + 450U) / 900U;
    } else {
        TIM4->CCR3 = period - period * (unsigned)(right < 0 ? -right : right) / 100U;
        TIM4->CCR4 = period - period * (unsigned)(left < 0 ? -left : left) / 100U;
    }
}

static volatile uint32_t ticks_ms;
static int boosting;
static uint32_t boost_at, boost_ms;

void SysTick_Handler(void)
{
    ++ticks_ms;
}

volatile unsigned leg_index;

static void apply_drive_mode(Motion m, int duty)
{
    switch (m) {
    case FORWARD:
        wheels(duty, duty);
        break;
    case VEER_LEFT:
        wheels(VEER_LEFT_INNER_DUTY, duty);
        break;
    case VEER_RIGHT:
        wheels(duty, 0);
        break;
    case REVERSE:    wheels(-duty, -duty); break;
    case TURN_LEFT:  wheels(0, duty); break;
    case TURN_RIGHT: wheels(duty, 0); break;
    default:         wheels(0, 0); break;
    }
}

enum Event { LEG_START, DRIVE, FRONT_MM, LEFT_MM, RIGHT_MM, TIME_TURN, WALL_TURN, FINISHED, SAMPLE, EDGE_TURN, MOTOR_PINS };
typedef struct {
    uint32_t ms;
    int16_t mm;
    uint16_t ccr3, ccr4, servo;
    uint8_t leg, event, action, boost;
} Record;

typedef char CheckSize[sizeof(Record) == 16 ? 1 : -1];
#include "route_flash.h"

static char stop_reason[12];
static uint32_t last_record;

static void record(enum Event event, int mm)
{
    Record data;
    Record *r = &data;
    r->ms = ticks_ms;
    r->leg = leg_index + 1U;
    r->event = event;
    r->action = motion;
    r->boost = boosting;
    r->mm = mm;
    r->ccr3 = TIM4->CCR3;
    r->ccr4 = TIM4->CCR4;
    r->servo = TIM3->CCR3;
    last_record = r->ms;
    append_log(r, event == FINISHED ? stop_reason : 0);
}

static void sample_if_due(void)
{
    if (ticks_ms - last_record >= 100U) record(SAMPLE, route[leg_index].guide == FRONT_WALL ? center_mm : left_mm);
}

static void apply_drive(Motion next, int duty)
{
    static int applied_duty;
    

    if (next == motion && duty == applied_duty) return;
    if (motion != STOP && next != STOP && (motion == REVERSE || next == REVERSE)) {
        wheels(0, 0);
        wait_us(1000);
    }

    /* Start each straight from the actual preceding motion. */
    boost_ms = 0;
    if (next == FORWARD) {
        if (motion == VEER_LEFT || motion == VEER_RIGHT)
            boost_ms = VEER_EXIT_BOOST_MS;
        else if (!is_forward_motion(motion))
            boost_ms = START_BOOST_MS;
    }
    boosting = boost_ms != 0;
    if (boosting) {
        boost_at = ticks_ms;
        wheels(duty, duty);
        TIM4->CCR3 = TIM4->CCR4 = 0;
    } else {
        apply_drive_mode(next, duty);
    }

    motion = next;
    applied_duty = duty;
    record(DRIVE, 0);
}

static void update_boost(uint32_t now)
{
    if (boosting && now - boost_at >= boost_ms) {
        boosting = 0;
        apply_drive_mode(motion, 100);
        record(DRIVE, 0);
    }
}

static void step_servo_toward(int *position, int target, uint32_t now, uint32_t *last_step)
{
    if (*position != target && now - *last_step >= 20U) {
        int delta = target - *position;
        if (delta > SERVO_STEP_US) delta = SERVO_STEP_US;
        if (delta < -SERVO_STEP_US) delta = -SERVO_STEP_US;
        *position += delta;
        TIM3->CCR3 = (uint16_t)(*position);
        *last_step = now;
    }
}




static int scan_at(int *position, int target, int front)
{
    uint32_t step = ticks_ms;
    int a, b, mm;
    while (*position != target)
        step_servo_toward(position, target, ticks_ms, &step);
    wait_ms(EDGE_SETTLE_MS);
    a = range_mm();
    wait_ms(ECHO_GAP_MS);
    b = range_mm();
    mm = a > 0 && b > 0 && a - b <= ALIGN_AGREE_MM && b - a <= ALIGN_AGREE_MM
        ? (a + b) / 2 : -1;
    record(front ? FRONT_MM : LEFT_MM, mm);
    return mm;
}

static const char *align_wall(int *position, int target, int front)
{
    unsigned pass;
    for (pass = 0; pass < 2; ++pass) {
        int low, high, middle;
        Motion fix;
        if (log_failed || log_count >= LOG_LIMIT - 10U) return "LOG LIMIT";
        display_status("SCAN", 0);
        low = scan_at(position, target - ALIGN_SPAN_US, front);
        high = scan_at(position, target + ALIGN_SPAN_US, front);
        middle = scan_at(position, target, front);
        if (!front) {
            left_mm = middle;
            display_left(middle);
        }
        if (front && middle < 0) return "NO ECHO";
        if (front && middle <= BRAKE_MM) return "BLOCKED";
        if (!front && middle > 0 && middle < EDGE_SIDE_MIN_MM) return "SIDE CLOSE";
        fix = aim_correction(low, high, middle);
        if (pass || fix == STOP || (front && middle <= WALL_MM)) break;
        display_status(fix == TURN_LEFT ? "FIX L" : "FIX R", 100);
        apply_drive(fix, 100);
        wait_ms(ALIGN_STEP_MS);
        apply_drive(STOP, 0);
    }
    return 0;
}

static const char *run_route(void)
{
    static const char *const label[] = {"STOP","FWD MAX","BACK","LEFT","RIGHT","VEER L","VEER R"};
    uint32_t last_step = 0, last_ping = 0;
    int position = SERVO_CENTER_US;
    Motion shown = STOP;
    for (leg_index = 0; leg_index < leg_count; ++leg_index) {
        const Leg *leg = &route[leg_index];
        Scan scan = {0};
        uint32_t steer_at = 0;
        uint32_t start = ticks_ms, progress_at = start;
        int reference_mm = 0;
        int follow_edge = leg->guide == LEFT_EDGE;
        int front = leg->guide == FRONT_WALL;
        int target = front ? SERVO_CENTER_US : EDGE_SERVO_US;
        int wall_mm_left = 0, candidate_mm = 0;
        unsigned clear_count = 0;
        unsigned clear_ms = EDGE_CLEAR_MS;
        uint32_t edge_at = 0;
        unsigned far_count = 0;
        uint32_t far_at = 0;
        int first = leg_index == 0;
        int first_edge = leg_index == 1;
        int b_down = leg_index == 7;
        int fast_edge = leg_index == 3 || b_down || leg_index == 8;
        int base = leg_index == 4;
        int base_scanned = 0;
        uint32_t lost_at = 0;
        int bottom_edge = fast_edge || base;
        unsigned bottom_clear_ms = fast_edge ? FAST_CLEAR_MS : EXIT_CLEAR_MS;
        int previous_left = 0;
        int sweep[3], offset = -ALIGN_SPAN_US;
        unsigned count = 0;
        int corner = leg_index == 2;
        int wall_mm = first ? FIRST_WALL_MM : (corner ? CORNER_WALL_MM : WALL_MM);
        uint32_t step_at = start, paused_at = start;
        const char *error;
        uint32_t pin_at = start;
        record(LEG_START, 0);
        display_leg(leg->name);
        if (front) display_range(1, -1);
        else display_left(-1);
        left_mm = center_mm = right_mm = -1;
        if (!first && !corner) {
            if (!front) {
                display_status("AIM LEFT", 0);
                left_mm = scan_at(&position, target, 0);
                if (left_mm > 0 && left_mm < EDGE_SIDE_MIN_MM) return "SIDE CLOSE";
            } else {
                error = align_wall(&position, target, front);
                if (error) return error;
            }
            start = progress_at = pin_at = last_ping = ticks_ms;
            shown = STOP;
            if (!front) apply_drive(FORWARD, 100);
        }
        for (;;) {
            uint32_t now = ticks_ms;
            int raw, mm, both_empty;
            unsigned settle = (first || !front) ? SERVO_SETTLE_MS : EDGE_SETTLE_MS;
            sample_if_due();
            if (log_failed || log_count >= LOG_LIMIT - 6U) return "LOG LIMIT";
            if (!first && front && reference_mm && motion == FORWARD &&
                now - progress_at >= (corner ? CORNER_APPROACH_MS : APPROACH_MS))
                return "NO APPROACH";
            if (leg->duration_ms && (!corner || motion == FORWARD) &&
                now - start >= leg->duration_ms) {
                if (follow_edge) return wall_mm_left ? "EDGE MISS" : "NO WALL";
                if (front) return "WALL MISS";
                break;
            }
            if (far_count >= 2 && now - far_at >= bottom_clear_ms) break;
            update_boost(now);
            if ((motion == VEER_RIGHT || motion == VEER_LEFT) &&
                now - steer_at >= (motion == VEER_RIGHT ? EXIT_RIGHT_MS : EXIT_VEER_MS))
                apply_drive(FORWARD, 100);
            /* Read the actual motor GPIO levels, not just the timer registers. */
            if (motion == FORWARD && now - pin_at >= 250U) {
                record(MOTOR_PINS, (GPIOB->IDR >> 8) & 0xF3U);
                pin_at = now;
            }
            if (shown != motion) {
                shown = motion;
                display_status(label[motion], 100);
                continue;
            }
            if (position != target) {
                step_servo_toward(&position, target, now, &last_step);
                continue;
            }
            if (now - last_step < settle || now - last_ping < ECHO_GAP_MS)
                continue;
            last_ping = now;
            raw = range_mm();
            if (front && raw > 0 && raw <= BRAKE_MM) {
                record(FRONT_MM, raw);
                return "BLOCKED";
            }
            both_empty = scan.echo_count == 1 && scan.first_echo < 0 && raw <= 0;
            mm = confirmed_echo(&scan, raw);
            if (!mm) continue;
            record(front ? FRONT_MM : LEFT_MM, mm);
            if (front) {
                center_mm = mm;
                if (first) {
                    /* Already aimed at A: keep rolling through missing or distant echoes. */
                    if (mm > 0 && mm <= wall_mm) {
                        if (motion == STOP) return "CHECK START";
                        break;
                    }
                } else {
                    if (mm < 0) {
                        if (motion != STOP || ++scan.misses >= 3) return "NO ECHO";
                        continue;
                    }
                    scan.misses = 0;
                    if (reference_mm && mm >= reference_mm + RECEDING_MM)
                        return "RANGE JUMP";
                    if (corner && mm <= OPEN_STOP_MM) return "BLOCKED";
                    if (mm <= wall_mm) break;
                    /* Move into view of the side panel before the first scan. */
                    if (corner && motion == FORWARD && ticks_ms - step_at >= CORNER_STEP_MS) {
                        apply_drive(STOP, 0);
                        paused_at = ticks_ms;
                        error = align_wall(&position, EDGE_SERVO_US, 0);
                        if (error) return error;
                        /* Resume only after a fresh, confirmed forward pair. */
                        shown = STOP;
                        display_status("FRONT", 0);
                        last_step = ticks_ms;
                        continue;
                    }
                    if (corner && motion == STOP) {
                        uint32_t pause = ticks_ms - paused_at;
                        start += pause;
                        progress_at += pause;
                        step_at = pin_at = ticks_ms;
                    }
                    if (!reference_mm || mm <= reference_mm - PROGRESS_MM) {
                        reference_mm = mm;
                        progress_at = ticks_ms;
                    }
                }
                if (motion == STOP) {
                    if (!corner) start = ticks_ms;
                    apply_drive(FORWARD, 100);
                }
                display_range(1, mm);
            } else {
                left_mm = mm;
                display_left(mm);
                if (mm > 0 && mm < EDGE_SIDE_MIN_MM) return "SIDE CLOSE";
                /* Keep edge detection on the normal beam. Never mix angles. */
                if (mm <= 0 || mm > EDGE_NEAR_MM || clear_count ||
                    (wall_mm_left && mm >= wall_mm_left + EDGE_OPENING_MM)) {
                    count = 0;
                    target = EDGE_SERVO_US;
                } else if (motion == FORWARD) {
                    sweep[count++] = mm;
                    if (count == 3) {
                        Motion fix = exit_adjustment(sweep[0], sweep[1], sweep[2], b_down);
                        count = 0;
                        /* Do not use the first oblique returns as A's bottom wall. */
                        if (base && !wall_mm_left) {
                            int near_pair = base_scanned && sweep[1] <= BASE_NEAR_MM &&
                                            mm <= BASE_NEAR_MM;
                            if (fix == STOP && abs(sweep[1] - mm) <= BASE_STABLE_MM &&
                                (near_pair || (abs(sweep[0] - sweep[1]) <= BASE_STABLE_MM &&
                                               abs(sweep[0] - mm) <= BASE_STABLE_MM))) {
                                wall_mm_left = near_pair ? (sweep[1] + mm) / 2 :
                                               (sweep[0] + sweep[1] + mm) / 3;
                                display_status("WALL", 100);
                                continue;
                            }
                            if (!base_scanned) {
                                base_scanned = 1;
                                apply_drive(STOP, 0);
                                paused_at = ticks_ms;
                                error = align_wall(&position, EDGE_SERVO_US, 0);
                                if (error) return error;
                                start += ticks_ms - paused_at;
                                last_ping = pin_at = ticks_ms;
                                shown = STOP;
                                apply_drive(FORWARD, 100);
                                continue;
                            }
                            if (fix == STOP) {
                                sweep[0] = sweep[1];
                                sweep[1] = mm;
                                count = 2;
                            }
                        }
                        if (fix != STOP) {
                            steer_at = ticks_ms;
                            apply_drive(fix, 100);
                        }
                        target = EDGE_SERVO_US;
                        if (!base && !b_down && fix == STOP && position == EDGE_SERVO_US &&
                            mm > EXIT_SCAN_MIN_MM && mm >= sweep[0] && (!follow_edge || wall_mm_left)) {
                            target += offset;
                            offset = -offset;
                        }
                    }
                }
                /* Legs 04, 09: check adjacent readings even across three-sample groups. */
                if (fast_edge && !b_down) {
                    int drop = previous_left - mm;
                    previous_left = 0;
                    if (motion == FORWARD && position == EDGE_SERVO_US && mm > 0 &&
                        mm <= EDGE_NEAR_MM && target == EDGE_SERVO_US) {
                        if (mm <= EDGE_GUARD_MM && drop >= EDGE_DROP_MM && drop <= 30) {
                            count = 0;
                            steer_at = ticks_ms;
                            apply_drive(VEER_RIGHT, 100);
                        } else previous_left = mm;
                    }
                }
                if (!follow_edge || position != EDGE_SERVO_US) continue;
                if (base && !wall_mm_left) continue;
                /* Legs 05 and 08 may lose echoes entirely after the board ends. */
                if ((base || b_down) && wall_mm_left) {
                    if (mm < 0) {
                        if (!scan.misses) lost_at = ticks_ms;
                        if (++scan.misses >= EDGE_LOST_GROUPS &&
                            ticks_ms - lost_at >= bottom_clear_ms) break;
                    } else scan.misses = 0;
                }
                /* Allow gaps between far echoes, but cancel on a real wall return. */
                if (bottom_edge && wall_mm_left && mm > 0) {
                    if (far_count == 1 && ticks_ms - far_at > EDGE_PAIR_MS)
                        far_count = 0;
                    if (far_count && mm >= wall_mm_left + EDGE_CONFIRM_MM)
                        far_count = 2;
                    else if (mm >= wall_mm_left + EDGE_OPENING_MM) {
                        far_at = ticks_ms;
                        far_count = 1;
                    } else far_count = 0;
                }
                if (!wall_mm_left) {
                    if (mm > 0 && mm <= EDGE_NEAR_MM) {
                        if (candidate_mm && mm <= candidate_mm + AGREE_MM &&
                            mm >= candidate_mm - AGREE_MM) {
                            wall_mm_left = (candidate_mm + mm) / 2;
                            display_status("WALL", 100);
                        }
                        candidate_mm = mm;
                    } else candidate_mm = 0;
                } else if (both_empty || mm >= wall_mm_left + EDGE_OPENING_MM ||
                           (first_edge && clear_count >= 3 && mm >= wall_mm_left + EXIT_HOLD_MM)) {
                    /* The recessed face of A gets closer as the rear clears the edge. */
                    if (!clear_count) {
                        edge_at = ticks_ms;
                        clear_ms = first_edge ? EXIT_CLEAR_MS : EDGE_CLEAR_MS;
                    }
                    /* Missing echoes alone cannot confirm the short clearance. */
                    if (clear_count < 3 && both_empty) clear_ms = EDGE_CLEAR_MS;
                    if (++clear_count == 3) display_status("CLEARING", 100);
                    if (clear_count >= 3 && ticks_ms - edge_at >= clear_ms) break;
                } else {
                    if (clear_count >= 3) display_status("WALL", 100);
                    clear_count = 0;
                }
            }
        }
        if (leg->turn == STOP) return "END";
        record(follow_edge ? EDGE_TURN : (front ? WALL_TURN : TIME_TURN),
               front ? center_mm : left_mm);
        apply_drive(leg->turn, 100);
        start = ticks_ms;
        shown = motion;
        display_status(label[motion], 100);
        while (ticks_ms - start < leg->turn_ms) {
            sample_if_due();
            if (log_failed || log_count >= LOG_LIMIT - 6U) return "LOG LIMIT";
            /* Hold the current angle through the chassis turn. */
        }
        apply_drive(STOP, 0);
        if (leg_index + 1U == leg_count) return "END";
    }
    return "END";
}



int main(void)
{
    const char *result;
    unsigned i;
    uint32_t reset = RCC->CSR;
    RCC->CSR |= RCC_CSR_RMVF;
    hardware_init();
    if (SERVO_ZERO_MODE) for (;;) {}
    wait_ms(300);
    display_init();
    if ((reset & RCC_CSR_PORRSTF) || !(reset & RCC_CSR_PINRSTF)) {
        display_status("RESET RUN", 0);
        for (;;) {}
    }
    display_status("V2.20 CHECK", 0);
    for (i = 0; i < 30; ++i) {
        display_range(1, range_mm());
        wait_ms(100);
    }
    if (!begin_log()) {
        display_status("SAVE FAIL", 0);
        for (;;) {}
    }
    SysTick_Config(SystemCoreClock / 1000U);
    result = run_route();
    apply_drive(STOP, 0);
    TIM3->CCR3 = leg_index == 4 ? EDGE_SERVO_US : SERVO_CENTER_US;
    for (i = 0; result[i] && i < sizeof(stop_reason) - 1U; ++i)
        stop_reason[i] = result[i];
    record(FINISHED, 0);
    if (!log_failed) {
        display_leg("SAVED");
        display_status(result, 0);
    } else display_status("SAVE FAIL", 0);
    for (;;) {}
}




