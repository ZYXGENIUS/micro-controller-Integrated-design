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
#define A_UP_MS 5580U /* Leg 06 including corrections. Run 26 turned early at 3720 ms. */
#define A_UP_RIGHT_MS 780U /* Leg 06 only. Estimated 120 degrees at 1040 ms. */
#define B_WEST_RIGHT_MS 750U /* Leg 07: leave a small margin for wall following. */

#define RIGHT_90_MS 1040U /* Run 9 rolling single-wheel turn. */
#define FIRST_WALL_MM 280
#define FIRST_RIGHT_MS 950U /* Leg 01 only. Favor slight understeer to keep A in view. */
#define LEFT_90_MS 700U /* Rolling left turns around A and B. */
/* Fixed left-facing position for edge and timed legs. Verify on the chassis. */
#define EDGE_SERVO_US 2300
#define EDGE_SETTLE_MS 350U
#define EDGE_NEAR_MM 650
#define EDGE_OPENING_MM 180
#define EXIT_HOLD_MM 80 /* Leg 02 only, after three clear readings. */
#define EXIT_CLEAR_MS 500U /* Legs 02 and 05. */
#define FAST_CLEAR_MS 400U /* Legs 04, 08, 09. */
#define EDGE_PAIR_MS 700U /* Maximum gap between valid far echoes. */
#define EDGE_CONFIRM_MM 150 /* Second echo may be closer than the first. */
#define BASE_STABLE_MM 8 /* Leg 05: maximum spread of three normal readings. */
#define BASE_NEAR_MM 300 /* Leg 05: allow a stable near pair after alignment. */
#define EDGE_LOST_GROUPS 4U /* Legs 05 and 08, only after acquiring the wall. */
#define EDGE_SIDE_MIN_MM 100
#define EXIT_GUARD_MM 155
#define EDGE_GUARD_MM 170 /* Legs 04, 09: react to a closing pair near the board. */
#define EDGE_DROP_MM 4
#define EXIT_SCAN_MIN_MM 190
#define EXIT_CLOSE_MM 6
#define EXIT_DRIFT_MM 10
#define B_DOWN_DRIFT_MM 6 /* Leg 08: correct rising left range sooner. */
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
#define FINISH_MS (PANEL_MS * 3U)
#define FINISH_RIGHT_MS 780U /* Match the rolling right turn after leg 06. */
#endif
