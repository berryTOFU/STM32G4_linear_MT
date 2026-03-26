#ifndef MOTOR_UTIL_H_
#define MOTOR_UTIL_H_
#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef enum
{
  MOTOR_DIR_STOP = 0,
  MOTOR_DIR_FORWARD,
  MOTOR_DIR_REVERSE,
} motor_dir_t;

#define UINT16_MAX_VALUE 0xFFFFu

// 시간 계산
uint16_t SecToTicks(uint16_t timeout_sec, uint16_t period_ms);
uint16_t TicksToSec(uint16_t ticks, uint16_t period_ms);

// raw값 -> 단위 angle 환산
int32_t RawTolerance1deg(int32_t adc_range, uint8_t angle_max);

// raw -> angle 변환
uint8_t AngleFromRaw(int32_t adc_min, int32_t adc_max, int32_t adc_range,
                     uint8_t angle_min, uint8_t angle_max, int32_t raw);

// angle -> raw 변환
int32_t RawFromAngle(int32_t adc_min, int32_t adc_max, int32_t adc_range,
                     uint8_t angle_min, uint8_t angle_max, uint8_t angle);

// 단조성 변환 (한 방향으로만 이동)
uint8_t ApplyMonotonicAngle(motor_dir_t dir, uint8_t angle_raw, uint8_t *prev_angle);

// 방향 결정
motor_dir_t DecideDirection(uint8_t cur_angle, uint8_t target_angle);

// 가-감속 스피드 계산기
uint8_t CalcSoftStartSpeed(uint16_t phase_ticks, uint16_t soft_ticks, uint8_t target_speed,
                           uint8_t min_speed, uint8_t min_operating_speed, uint8_t max_speed);

uint8_t CalcSoftStopSpeed(int32_t raw_diff, int32_t brake_dist_raw, uint8_t target_speed,
                          uint8_t min_speed, uint8_t min_operating_speed, uint8_t max_speed);

#endif
