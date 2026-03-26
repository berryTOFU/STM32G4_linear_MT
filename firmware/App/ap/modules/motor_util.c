#include "motor_util.h"
#include "util.h" // clampU8, smoothstep

uint16_t SecToTicks(uint16_t timeout_sec, uint16_t period_ms)
{
  uint32_t ticks = ((uint32_t)timeout_sec * 1000u) / (uint32_t)period_ms;
  if (ticks > 0xFFFFu) ticks = 0xFFFFu;
  return (uint16_t)ticks;
}

uint16_t TicksToSec(uint16_t ticks, uint16_t period_ms)
{
  uint32_t ms = (uint32_t)ticks * (uint32_t)period_ms;
  return (uint16_t)(ms / 1000u);
}

int32_t RawTolerance1deg(int32_t adc_range, uint8_t angle_max)
{
  if (angle_max == 0) angle_max = 1;
  int32_t tol = adc_range / (int32_t)angle_max;
  if (tol < 1) tol = 1;
  return tol;
}

uint8_t AngleFromRaw(int32_t adc_min, int32_t adc_max, int32_t adc_range,
                     uint8_t angle_min, uint8_t angle_max, int32_t raw)
{
  if (raw < adc_min) raw = adc_min;
  if (raw > adc_max) raw = adc_max;

  int32_t offset = raw - adc_min;
  if (offset < 0) offset = 0;

  int32_t range = (adc_range <= 0) ? 1 : adc_range;
  int32_t angle = (offset * (int32_t)angle_max) / range;

  if (angle < (int32_t)angle_min) angle = (int32_t)angle_min;
  if (angle > (int32_t)angle_max) angle = (int32_t)angle_max;

  return (uint8_t)angle;
}

int32_t RawFromAngle(int32_t adc_min, int32_t adc_max, int32_t adc_range,
                     uint8_t angle_min, uint8_t angle_max, uint8_t angle)
{
  angle = clampU8(angle, angle_min, angle_max);

  int32_t range  = (adc_range <= 0) ? 1 : adc_range;
  int32_t offset = ((int32_t)angle * range) / (int32_t)angle_max;

  int32_t raw = adc_min + offset;
  if (raw < adc_min) raw = adc_min;
  if (raw > adc_max) raw = adc_max;
  return raw;
}

uint8_t ApplyMonotonicAngle(motor_dir_t dir, uint8_t angle_raw, uint8_t *prev_angle)
{
  if (prev_angle == NULL) return angle_raw;

  switch (dir)
  {
    case MOTOR_DIR_FORWARD:
      if (angle_raw >= *prev_angle) *prev_angle = angle_raw;
      return *prev_angle;

    case MOTOR_DIR_REVERSE:
      if (angle_raw <= *prev_angle) *prev_angle = angle_raw;
      return *prev_angle;

    case MOTOR_DIR_STOP:
    default:
      *prev_angle = angle_raw;
      return angle_raw;
  }
}

motor_dir_t DecideDirection(uint8_t cur_angle, uint8_t target_angle)
{
  if (cur_angle == target_angle) return MOTOR_DIR_STOP;
  return (cur_angle < target_angle) ? MOTOR_DIR_FORWARD : MOTOR_DIR_REVERSE;
}

uint8_t CalcSoftStartSpeed(uint16_t phase_ticks, uint16_t soft_ticks, uint8_t target_speed,
                           uint8_t min_speed, uint8_t min_operating_speed, uint8_t max_speed)
{
  target_speed = clampU8(target_speed, min_speed, max_speed);

  uint8_t start_speed = min_speed;
  if (target_speed >= min_operating_speed)
    start_speed = min_operating_speed;

  float t = (soft_ticks == 0) ? 1.0f : ((float)phase_ticks / (float)soft_ticks);
  if (t > 1.0f) t = 1.0f;
  if (t < 0.0f) t = 0.0f;

  float speed_value = (float)start_speed + smoothstep(t) * (float)(target_speed - start_speed);
  if (speed_value < 0.0f) speed_value = 0.0f;
  if (speed_value > (float)max_speed) speed_value = (float)max_speed;

  return (uint8_t)(speed_value + 0.5f);
}

uint8_t CalcSoftStopSpeed(int32_t raw_diff, int32_t brake_dist_raw, uint8_t target_speed,
                          uint8_t min_speed, uint8_t min_operating_speed, uint8_t max_speed)
{
  target_speed = clampU8(target_speed, min_speed, max_speed);
  if (brake_dist_raw <= 0) brake_dist_raw = 1;

  uint8_t min_spd = min_speed;
  if (target_speed >= min_operating_speed)
    min_spd = min_operating_speed;

  float t = (float)raw_diff / (float)brake_dist_raw;
  if (t > 1.0f) t = 1.0f;
  if (t < 0.0f) t = 0.0f;

  float speed_value = (float)min_spd + smoothstep(t) * (float)(target_speed - min_spd);
  if (speed_value < 0.0f) speed_value = 0.0f;
  if (speed_value > (float)max_speed) speed_value = (float)max_speed;

  return (uint8_t)(speed_value + 0.5f);
}
