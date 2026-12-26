#include "stm32f10x.h"
#include "config.h"
#include "avoid.h"
#include "display.h"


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
        wheels(duty, VEER_RIGHT_INNER_DUTY);
        break;
    case REVERSE:    wheels(-duty, -duty); break;
    case TURN_LEFT:  wheels(0, duty); break;
    case TURN_RIGHT: wheels(duty, 0); break;
    default:         wheels(0, 0); break;
    }
}

volatile unsigned leg_index;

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
        if (motion == TURN_LEFT || motion == TURN_RIGHT)
            boost_ms = TURN_EXIT_BOOST_MS;
        else if (motion == VEER_LEFT || motion == VEER_RIGHT)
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




/* After turn 1, keep the probe centered and isolate full-speed drive. */
static const char *exit_test(void)
{
    uint32_t start = ticks_ms, ping = start, pins = start;
    leg_index = 1;
    record(LEG_START, 0);
    display_leg("02 EXIT TEST");
    display_status("FWD MAX", 100);
    while (ticks_ms - start < 2000U) {
        uint32_t now = ticks_ms;
        update_boost(now);
        if (now - pins >= 250U) {
            record(MOTOR_PINS, (GPIOB->IDR >> 8) & 0xF3U);
            pins = now;
        }
        if (now - ping >= ECHO_GAP_MS) {
            ping = now;
            center_mm = range_mm();
            record(FRONT_MM, center_mm);
            if (center_mm > 0 && center_mm <= OPEN_STOP_MM) return "BLOCKED";
        }
    }
    return "TEST END";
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
        SideTrend trend = {0};
        uint32_t steer_at = 0;
        uint32_t start = ticks_ms, progress_at = start;
        int reference_mm = 0;
        int follow_edge = leg->guide == LEFT_EDGE;
        int front = leg->guide == FRONT_WALL;
        int target = front ? SERVO_CENTER_US : EDGE_SERVO_US;
        int wall_mm_left = 0, candidate_mm = 0;
        unsigned clear_count = 0;
        uint32_t edge_at = 0;
        int wall_mm = leg_index == 0 ? FIRST_WALL_MM : WALL_MM;
        int first = leg_index == 0;
        int launch = !front && position == SERVO_CENTER_US;
        uint32_t pin_at = start;
        record(LEG_START, 0);
        display_leg(leg->name);
        if (front) display_range(1, -1);
        else display_left(-1);
        left_mm = center_mm = right_mm = -1;
        for (;;) {
            uint32_t now = ticks_ms;
            int raw, mm, both_empty;
            unsigned settle = first ? SERVO_SETTLE_MS : EDGE_SETTLE_MS;
            sample_if_due();
            if (log_failed || log_count >= LOG_LIMIT - 6U) return "LOG LIMIT";
            if (!first && front && reference_mm && now - progress_at >= APPROACH_MS)
                return "NO APPROACH";
            if (first && now - start >= 6000U) return "WALL MISS";
            if (leg->duration_ms && now - start >= leg->duration_ms) {
                if (follow_edge) return wall_mm_left ? "EDGE MISS" : "NO WALL";
                if (front) return "WALL MISS";
                break;
            }
            update_boost(now);
            if (motion == VEER_RIGHT && now - steer_at >= VEER_MS)
                apply_drive(FORWARD, 100);
            /* Read the actual motor GPIO levels, not just the timer registers. */
            if (motion == FORWARD && now - pin_at >= 250U) {
                record(MOTOR_PINS, (GPIOB->IDR >> 8) & 0xF3U);
                pin_at = now;
            }
            if (launch) {
                if (shown != motion) {
                    display_status("ROLL", 100);
                    shown = motion;
                }
                if (now - start < TURN_EXIT_BOOST_MS) continue;
                launch = 0;
                display_status("AIM LEFT", 100);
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
                    if (!reference_mm || mm <= reference_mm - PROGRESS_MM) {
                        reference_mm = mm;
                        progress_at = ticks_ms;
                    }
                    if (leg_index == 2 && mm <= OPEN_STOP_MM) return "BLOCKED";
                    if (mm <= wall_mm) break;
                }
                if (motion == STOP) {
                    start = ticks_ms;
                    apply_drive(FORWARD, 100);
                }
                display_range(1, mm);
            } else {
                left_mm = mm;
                display_left(mm);
                if (mm > 0 && mm < EDGE_SIDE_MIN_MM) return "SIDE CLOSE";
                if (boosting || clear_count || (steer_at && ticks_ms - steer_at < DRIFT_COOLDOWN_MS)) {
                    trend.samples = 0;
                } else if (closing_left(&trend, mm)) {
                    steer_at = ticks_ms;
                    apply_drive(VEER_RIGHT, 100);
                }
                if (!follow_edge) continue;
                if (!wall_mm_left) {
                    if (mm > 0 && mm <= EDGE_NEAR_MM) {
                        if (candidate_mm && mm <= candidate_mm + AGREE_MM &&
                            mm >= candidate_mm - AGREE_MM) {
                            wall_mm_left = (candidate_mm + mm) / 2;
                            display_status("WALL", 100);
                        }
                        candidate_mm = mm;
                    } else candidate_mm = 0;
                } else if (both_empty || mm >= wall_mm_left + EDGE_OPENING_MM) {
                    if (!clear_count) edge_at = ticks_ms;
                    if (++clear_count == 3) display_status("CLEARING", 100);
                    if (clear_count >= 3 && ticks_ms - edge_at >= EDGE_CLEAR_MS) break;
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
        apply_drive(FORWARD, 100);
        if (leg_index == 0) return exit_test();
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
    display_status("EXIT CHECK", 0);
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
    TIM3->CCR3 = SERVO_CENTER_US;
    for (i = 0; result[i] && i < sizeof(stop_reason) - 1U; ++i)
        stop_reason[i] = result[i];
    record(FINISHED, 0);
    if (!log_failed) {
        display_leg("SAVED");
        display_status(result, 0);
    } else display_status("SAVE FAIL", 0);
    for (;;) {}
}




