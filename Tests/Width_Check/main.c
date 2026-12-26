#include "stm32f10x.h"
#include "config.h"
#include "display.h"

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
    TIM4->CCR3 = 0;
    TIM4->CCR4 = 0;
    TIM4->CCMR2 = TIM_CCMR2_OC3M_2 | TIM_CCMR2_OC3M_1 | TIM_CCMR2_OC3PE |
                  TIM_CCMR2_OC4M_2 | TIM_CCMR2_OC4M_1 | TIM_CCMR2_OC4PE;
    TIM4->CCER = TIM_CCER_CC3E | TIM_CCER_CC4E;
    TIM4->EGR = TIM_EGR_UG;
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

static int sample(void)
{
    int a[5], n = 0, i, j, d;
    for (i = 0; i < 5; ++i) {
        d = range_mm();
        wait_ms(65);
        if (d < 20 || d > 500) continue;
        for (j = n; j > 0 && a[j-1] > d; --j) a[j] = a[j-1];
        a[j] = d;
        ++n;
    }
    if (n < 3) return -1;
    for (i = 0; i + 2 < n; ++i)
        if (a[i+2] - a[i] <= 6) return a[i+1];
    return -1;
}

static void measure(int target, const char *name, unsigned row)
{
    int pulse = TIM3->CCR3, i;
    display_leg("MOVING");
    display_range(row, -1);
    while (pulse != target) {
        int step = target - pulse;
        pulse += step > 50 ? 50 : (step < -50 ? -50 : step);
        TIM3->CCR3 = pulse;
        wait_ms(20);
    }
    wait_ms(400);
    display_leg(name);
    for (i = 0; i < 18; ++i) display_range(row, sample());
}

int main(void)
{
    hardware_init();
    wait_ms(200);
    display_init();
    display_leg("CENTER");
    display_range(1, -1);
    display_range(2, -1);
    wait_ms(2500);
    for (;;) {
        measure(SERVO_LEFT_US, "LIVE LEFT", 1);
        measure(SERVO_RIGHT_US, "LIVE RIGHT", 2);
    }
}
