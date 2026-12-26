#ifndef FOLLOWER_CONFIG_H
#define FOLLOWER_CONFIG_H

/* 0: TRIG / pulse-width ECHO (HC-SR04). 1: course CS10DA receiver. */
#ifndef USE_CS10DA
#define USE_CS10DA 0
#endif

#define SERVO_ZERO_MODE       0    /* Hold center for horn installation. */
#define SERVO_CENTER_US       1500
#define SERVO_LEFT_US         (SERVO_CENTER_US + 300)
#define SERVO_RIGHT_US        (SERVO_CENTER_US - 300)
#define SERVO_STEP_US         150  /* 2 frames (40 ms) smooth ramp to +/-300 us. */
#define SERVO_SETTLE_MS       135U /* Full mechanical settle after reaching target pulse. */
#define ECHO_GAP_MS           38U  /* Clean 2-ping confirmation gap without echo overlap. */

#define AGREE_MM              70
/* TIM4 PWM2: 0 = full drive, 900 = off at 72 MHz. */
#define VEER_LEFT_INNER_DUTY  90
#define RIGHT_CRUISE_TICKS 0U
#define LEFT_CRUISE_TICKS  0U
#define START_BOOST_MS      280U
#define ALIGN_SPAN_US 100
#define ALIGN_DIFF_MM 10
#define ALIGN_STEP_MS 100U
#define ALIGN_AGREE_MM 10
#define VEER_EXIT_BOOST_MS  120U
#define LEFT_FORWARD_SIGN     1
#define RIGHT_FORWARD_SIGN    1
/* Initial estimates only. Calibrate from rolling starts. */
#define PANEL_MS 1200U
#define LEFT_90_MS 1040U /* Trial mirror of measured right turn. */
#define RIGHT_90_MS 1040U /* Run 9 rolling single-wheel turn. */
#define FIRST_WALL_MM 280
#define FIRST_RIGHT_MS RIGHT_90_MS
#define A_DOWN_LEFT_MS 700U /* Rolling 90-deg left turn at outer corners. */
/* Fixed left-facing position for edge and timed legs. Verify on the chassis. */
#define EDGE_SERVO_US 2300
#define EDGE_SETTLE_MS 350U
#define EDGE_NEAR_MM 650
#define EDGE_OPENING_MM 180
#define EXIT_HOLD_MM 80 /* Hold threshold after three clear readings. */
#define EXIT_CLEAR_MS 500U /* Outer-corner rear clearance from first far/open reading. */
#define EDGE_ARM_MS 900U /* Multi-panel legs: travel time before empty-only short clear. */
#define WALL_TRACK_DIFF_MM 50 /* Smoothly track gradual drift along long walls without tracking jumps. */
#define BACK_PAUSE_MS 100U /* Short stop before/after reversing to the axis. */
#define A_UP_BACK_MS 850U /* Leg 06: back up from A top edge to channel axis. */
#define B_UP_BACK_MS 850U /* Leg 10: back up from B top edge to finish axis. */
#define EDGE_SIDE_MIN_MM 100
#define EXIT_GUARD_MM 155
#define A_DOWN_GUARD_MM 170 /* Leg 04: react to a closing pair near the board. */
#define A_DOWN_DROP_MM 4
#define EXIT_SCAN_MIN_MM 190
#define EXIT_CLOSE_MM 6
#define EXIT_DRIFT_MM 10
#define EXIT_VEER_MS 160U
#define EXIT_RIGHT_MS 130U /* Single-wheel correction while rolling. */
#define EDGE_LEAD_MM 80U
#define EDGE_CLEAR_MS ((EDGE_LEAD_MM + SENSOR_TO_REAR_MM + BODY_WIDTH_MM / 2U + TURN_MARGIN_MM) * 1000U / CRUISE_MM_S)
/* Rough footprint from the car photo. Run 4: ~170 mm/s once rolling. */
#define SENSOR_TO_REAR_MM 210U
#define BODY_WIDTH_MM 160U
#define TURN_MARGIN_MM 30U
#define CRUISE_MM_S 170U
#define EDGE_TIMEOUT_MS 10000U
#define WALL_MM 350
#define CORNER_WALL_MM 280 /* Leg 03 only. Run 16 turned early at 346 mm. */
#define CORNER_STEP_MS 320U /* Stop at the next confirmed front reading. */
#define CORNER_APPROACH_MS 600U /* Allow a fresh front pair after restarting. */
#define APPROACH_MS 450U
#define PROGRESS_MM 40
#define RECEDING_MM 100
#define OPEN_STOP_MM 220
#define BRAKE_MM 100
#define FINISH_MS (PANEL_MS * 2U)
#endif
