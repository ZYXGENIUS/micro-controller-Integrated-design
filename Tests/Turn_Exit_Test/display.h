#ifndef FOLLOWER_DISPLAY_H
#define FOLLOWER_DISPLAY_H

/* TIM2 microsecond time base provided by main.c. */
void wait_us(unsigned us);
void display_init(void);
void display_leg(const char *name);
void display_left(int mm);
void display_range(unsigned row, int mm);
void display_status(const char *action, unsigned duty);

#endif

