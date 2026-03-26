#include "linear_motor.h"

#include "adc.h"
#include "hampel_filter.h"
#include "pwm.h"
#include "swtimer.h"

// 유틸 관련
#include "motor_util.h"
#include "util.h"


#ifdef _USE_HW_CLI
#include "cli.h"
#include "cli_gui.h"
#include "reset.h"
static void cliLinearMt(cli_args_t *args);
#endif

/*
 * ============================================================================
 * 1) 실시간 보장을 위해 swtimer(=SysTick 기반) LOOP 타이머로 제어 tick을 실행
 * 2) 1 tick = 1 raw 샘플 (Queue에서 뽑아온다. )(제어 tick 내부에서만)
 * 3) 도달 판정은 raw 기반(1deg 환산 raw tolerance)으로 통일
 * 4) Soft ON/OFF + B안 braking 유지
 * 5) 구조체 최소화
 * 6) Hampel 필터 상태 분리
 * 7) Timeout + Flash 저장/로드
 * ============================================================================
 */

typedef enum
{
  MOTOR_STATE_IDLE = 0,
  MOTOR_STATE_SOFT_START,
  MOTOR_STATE_CRUISE,
  MOTOR_STATE_SOFT_STOP,
} motor_state_t;

/**
 * @brief Flash 저장
 */
#define MOTOR_FLASH_VERSION 1u

typedef struct
{
  uint32_t magic_number; // FLASH_MAGIC_NUMBER
  uint16_t timeout_sec;  // 1~255
  uint16_t reserved0;    // align/예약(0)
  int32_t  adc_min;
  int32_t  adc_max;
  uint16_t crc16;
  uint16_t reserved1;    // 0
} motor_config_flash_t;

/**
 * @brief 모터 hw 정의
 */
typedef struct
{
  uint8_t adc_ch;
  uint8_t pwm_forward;
  uint8_t pwm_reverse;
} motor_hw_t;

static const motor_hw_t motor_hw_tbl[MAX_MOTOR] =
{
  {MOTOR_ADC_CH, MOTOR_PWM_A, MOTOR_PWM_B},
};

/**
 * @brief 캘리브레이션
 */
typedef struct
{
  int32_t adc_min;
  int32_t adc_max;
  int32_t adc_range;
} motor_cal_t;

/**
 * @brief 런타임용 상태 구조체
 */
typedef struct
{
  int32_t prev_raw;             // hampel 필터 적용 후의 가장 최근 adc값
  uint8_t angle;                // 현재 모터 위치 각도
  uint8_t speed;                // 현재 적용중인 속도

  uint8_t target_angle;         // 목표 각도
  uint8_t pending_speed;        // 예약 속도 (다음 명령과 충돌 방지)
  uint8_t target_speed;         // 목표 속도

  motor_state_t state;          // 상태 머신의 현재 state
  motor_dir_t   direction;      // 현재 이동 방향
  bool          is_running;     // 모터 구동 여부
  bool          is_direct_mode; // 직접 구동(다이렉트) 모드 여부

  // |-- SOFT START --|-- CRUISE MOVE --|-- SOFT STOP--|의 구간이 존재
  // soft_tick은 START 혹은 STOP의 총 TICK을 기록 하기 위함이며,
  // phase_tick의 경우 현재 모터가 구간 내에서 얼마나 왔는지를 측정하기 위한 타이머이다. (cruise에선 측정하지 않는다.)
  uint16_t soft_ticks;  // "(Soft)Start&STOP" 구간의 전체 Tick수, 호출자가 요청한 soft_time을 tick으로 환산한 값
  uint16_t phase_ticks; // "(Soft)Start&STOP" 구간의 현재 진행 Tick 수, 현재 Soft구간에서 몇 Tick이 경과했는지 기록

  // 구간에 상관없이 전체적으로 기록
  uint16_t move_elapsed_ticks; // 한 명령이 시작되어 끝날때까지 계속 기록하는 타이머
  uint16_t move_timeout_ticks; // 모터의 기구적 문제 혹은 기계적 문제로 영원히 도달하지 못하는 상황을 방지하기 위해 기록하는 타이머

  int32_t start_raw;           // "Soft Start"지점에서 한번 기록되는 초기 adc_raw값
  int32_t brake_dist_raw;      // 감속할 때 필요한 거리, "Soft Start"에서 기록한다.

  uint8_t prev_angle;          // 이전 tick의 각도값 (단조성 보장용)
} motor_runtime_t;

/**
 * @brief 전역 변수
 * - init 여부
 * - calibration 테이블
 * - 런타임 테이블
 * - stall 테이블
 *  -
 */
static bool is_init = false;

/**
 * @brief 함펠 필터는 두개로 분리한다.
 *        Read할때의 adc값과
 *        제어할때의 adc값을 분리하지 않으면 샘플링 갱신 주기가 틀어지게된다.
 *        또한 필요시 상수 튜닝이 분리된다는 장점이있지만 해당 코드에서는 활용하진 않음.
 */
static Hampel_t ctr_hampel_tbl[MAX_MOTOR];
static Hampel_t read_hampel_tbl[MAX_MOTOR];

static motor_cal_t     motor_cal_tbl[MAX_MOTOR];
static motor_runtime_t motor_runtime_tbl[MAX_MOTOR];

// 모터 stall 로직 -> 물리적 막힘 -> 가압 시간 부여
static int32_t  stall_prev_raw_tbl[MAX_MOTOR];            // 이전 raw값(런타임 구조체의 prev_raw를 계속 push)
static uint16_t stall_stable_ticks_tbl[MAX_MOTOR];        // adc값이 변하지 않는채로 몇 Tick이나 지났는지? -> stall 판정
static uint16_t stall_hold_ticks_tbl[MAX_MOTOR];          // 가압 유지 시간

static swtimer_handle_t control_timer_handle;             // 타이머 핸들러
static bool             is_control_timer_running = false; // Timer가 작동 중인가?

/**
 * @brief 임계 구역 진입 - Systick 인터럽트로부터 공유 변수를 보호한다. (runtime 및 calibration, stall등의 구조체 변수)
 */
static inline uint32_t enterCriticalSection(void)
{
  // 1). 현재 인터럽트 활성화 여부를 검사한다.
  uint32_t primask = __get_PRIMASK();
  // 2). 모든 인터럽트를 비활성화 한다.
  __disable_irq();

  // 3). 저장된 상태를 반환한다. (이후 exit에서 복원용으로 쓰인다.)
  return primask;
}

/**
 * @brief 임계 구역 탈출 - 진입 전 상태를 복원한다.
 */
static inline void exitCriticalSection(uint32_t primask)
{
  // 진입 전에 인터럽트가 활성화(0)였을 때만 다시 켠다.
  // 이미 꺼져 있었으면(1) 건드리지 않는다. 
  if (!primask)
  {
    __enable_irq();
  }
}

/**
 * @brief PWM 출력
 */
static void applyPwmOutput(uint8_t ch, motor_dir_t direction, uint8_t speed)
{
  if (speed > MOTOR_MAX_SPEED)
    speed = MOTOR_MAX_SPEED;

  // 호출자가 제시한 speed값을 pwm값으로 매핑한다.
  uint16_t pwm = (uint16_t)speed * (uint16_t)MAX_PWM_VALUE / (uint16_t)MOTOR_MAX_SPEED;

  // 호출자가 제시한 direction을 분기로 실제 pwm을 부여한다.
  switch (direction)
  {
    case MOTOR_DIR_FORWARD:
      pwmWrite(motor_hw_tbl[ch].pwm_forward, pwm);
      pwmWrite(motor_hw_tbl[ch].pwm_reverse, 0);
      break;

    case MOTOR_DIR_REVERSE:
      pwmWrite(motor_hw_tbl[ch].pwm_forward, 0);
      pwmWrite(motor_hw_tbl[ch].pwm_reverse, pwm);
      break;

    case MOTOR_DIR_STOP:
    default:
      pwmWrite(motor_hw_tbl[ch].pwm_forward, 0);
      pwmWrite(motor_hw_tbl[ch].pwm_reverse, 0);
      break;
  }
}

/**
 * @brief 내부 상태 초기화 (강제 stop)
 */

static void linearMtHalt(uint8_t motor_index)
{
  motor_runtime_t *motor = &motor_runtime_tbl[motor_index];

  // 주석으로 의미를 적어두겠음.

  // 모터가 동작중인가?
  motor->is_running = false;
  // 직접 제어 state인가?
  motor->is_direct_mode = false;
  // state를 초기화
  motor->state = MOTOR_STATE_IDLE;
  // 방향은 stop으로 초기화
  motor->direction = MOTOR_DIR_STOP;
  // 속도 초기화
  motor->speed = 0;
  // 타이머 초기화
  motor->phase_ticks        = 0;
  motor->move_elapsed_ticks = 0;
  // 목표를 현재 위치로 맞춘다. (정지 상태에서 잔여 목표 제거)
  motor->target_angle = motor->angle;

  // stall 상태도 초기화 한다.
  stall_stable_ticks_tbl[motor_index] = 0;
  stall_hold_ticks_tbl[motor_index]   = 0;
  stall_prev_raw_tbl[motor_index]     = motor->prev_raw;

  // 멈춘다.
  applyPwmOutput(motor_index, MOTOR_DIR_STOP, 0);
}

/**
 * @brief stall관련 변수를 초기화 한다. (중복 제거용)
 */
static void resetStall(uint8_t ch, int32_t current_raw)
{
  stall_stable_ticks_tbl[ch] = 0;
  stall_hold_ticks_tbl[ch]   = 0;
  stall_prev_raw_tbl[ch]     = current_raw;
}

/**
 * @brief Tick마다 일어나는 Update함수
 */
static void linearMtTickProcess(void)
{
  for (uint8_t i = 0; i < MAX_MOTOR; i++)
  {
    motor_runtime_t *motor = &motor_runtime_tbl[i];
    motor_cal_t     *cal   = &motor_cal_tbl[i];

    // 1). raw 1회 샘플링 + Hampel (제어용이므로 별도의 필터를 사용한다.)
    int32_t raw     = adcRead(motor_hw_tbl[i].adc_ch);
    raw             = hampelFilter(&ctr_hampel_tbl[i], raw, FILTER_SAMPLE_NUM, HAMPEL_THRESHOLD);
    motor->prev_raw = raw;

    // 2). angle 계산 + 단조성
    uint8_t angle = AngleFromRaw(cal->adc_min, cal->adc_max, cal->adc_range,
                                 ANGLE_MIN, ANGLE_MAX, raw);
    angle         = ApplyMonotonicAngle(motor->direction, angle, &motor->prev_angle);
    motor->angle  = angle;

    // 3). 동작 중이 아니면 PWM off
    if (!motor->is_running)
    {
      continue;
    }

    // 4). 동작 시작 tick 타이머를 하나 증가시킨다.
    motor->move_elapsed_ticks++;

    // 5). 전체 동작 시간이 제한을 초과하면 강제 정지 한다.
    if (motor->move_timeout_ticks > 0 &&
        motor->move_elapsed_ticks >= motor->move_timeout_ticks)
    {
      linearMtHalt(i);
      continue;
    }

    // 6). 만약 stall이 detect되어 가압 유지 시간이 들어왔다면 
    if (stall_hold_ticks_tbl[i] > 0)
    {
      // 계속 밀어 본다.
      applyPwmOutput(i, motor->direction, motor->speed);

      // 가압 유지 시간을 하나씩 줄여 나간다.
      stall_hold_ticks_tbl[i]--;

      // 가압 유지 시간이 0에 수렴했을때 강제 정지 한다.
      if (stall_hold_ticks_tbl[i] == 0)
      {
        logPrintf("[MOTOR] stall hold done -> stop (idx=%u)\n", (unsigned)i);
        linearMtHalt(i);
      }
      continue;
    }

    {
      // 7). 이전 ADC값과 현재 ADC값의 차를 구한다. (움직이고 있는지 판단)
      int32_t adc_difference = abs(raw - stall_prev_raw_tbl[i]);

      // 8). 차이가 크다면 -> 움직이고 있다.
      if (adc_difference > MOTOR_STALL_DIFF_TH_RAW)
      {
        stall_stable_ticks_tbl[i] = 0;
        stall_prev_raw_tbl[i]     = raw; // 움직였을 때만 갱신
      }
      else
      {
        if (stall_stable_ticks_tbl[i] < UINT16_MAX_VALUE)
          stall_stable_ticks_tbl[i]++;
      }

      // 안 움직인 시간이 stall 판정 기준을 넘으면 stall로 확정
      if (stall_stable_ticks_tbl[i] >= MOTOR_STALL_DETECT_TICKS)
      {
        stall_stable_ticks_tbl[i] = 0;
        // 가압 유지 시간 부여: 이 틱 수만큼 현재 PWM을 유지하며 밀어본다
        stall_hold_ticks_tbl[i] = MOTOR_STALL_HOLD_TICKS;

        logPrintf("[MOTOR] stall detected (idx=%u raw=%ld dir=%d spd=%u) -> hold %u ticks\n",
                  (unsigned)i,
                  (long)raw,
                  (int)motor->direction,
                  (unsigned)motor->speed,
                  (unsigned)stall_hold_ticks_tbl[i]);
      }
    }

    // 9). direction mode : 호출자가 직접 제어 모드를 선택했다면, (상태머신을 타지않고 바로 제어)
    if (motor->is_direct_mode)
    {
      applyPwmOutput(i, motor->direction, motor->speed);
      continue;
    }

    // 10). 상태 머신

    // 목표 위치를 raw값으로 구한다.
    int32_t target_raw = RawFromAngle(cal->adc_min, cal->adc_max, cal->adc_range,
                                      ANGLE_MIN, ANGLE_MAX, motor->target_angle);
    int32_t raw_diff   = absI32(raw - target_raw);
    // 1도 = adc -> raw값으로 1도 정도를 계산해 오차허용 범위로 잡는다.
    int32_t raw_tolerance = RawTolerance1deg(cal->adc_range, ANGLE_MAX);
    // 가야할 방향을 정한다.
    motor->direction = DecideDirection(motor->angle, motor->target_angle);


    // 10-1). STOP

    // 가야할 방향이 STOP 이거나, 도착 거리까지 오차 범위 안에 들어왔다면
    if (motor->direction == MOTOR_DIR_STOP || raw_diff <= raw_tolerance)
    {
      // soft_time이 0일시 강제 stop
      if (motor->soft_ticks == 0)
      {
        linearMtHalt(i);
        continue;
      }
      else
      {
        // soft_time이 0보다 큰 값일 경우 tolerance만큼 거리를 일부러 증가시켜, 천천히 멈추도록 유도한다.
        motor->state = MOTOR_STATE_SOFT_STOP;

        if (motor->brake_dist_raw < raw_tolerance)
          motor->brake_dist_raw = raw_tolerance;
      }
    }

    // 10-2). CRUISE
    // soft_time = 0이라면 아래 상태 머신에 진입하지 않고 바로 등속 모드로 진입한다.
    if (motor->soft_ticks == 0)
    {
      motor->state = MOTOR_STATE_CRUISE;
      motor->speed = motor->target_speed;
      applyPwmOutput(i, motor->direction, motor->speed);
      continue;
    }
    
    // 10.3). STATE 머신
    switch (motor->state)
    {
      case MOTOR_STATE_IDLE:
      default:
        {
          motor->state          = MOTOR_STATE_SOFT_START;
          motor->phase_ticks    = 0;
          motor->start_raw      = raw;
          motor->brake_dist_raw = 0;

          motor->speed = CalcSoftStartSpeed(0, motor->soft_ticks, motor->target_speed,
                                            MOTOR_MIN_SPEED, MOTOR_MIN_OPERATING_SPEED, MOTOR_MAX_SPEED);
        }
        break;

      case MOTOR_STATE_SOFT_START:
        {
          motor->speed = CalcSoftStartSpeed(motor->phase_ticks, motor->soft_ticks, motor->target_speed,
                                            MOTOR_MIN_SPEED, MOTOR_MIN_OPERATING_SPEED, MOTOR_MAX_SPEED);
          motor->phase_ticks++;
          
          // 현재 위치와 시작점의 위치의 차를 계산하여 "SOFT START"지점 이동한 거리를 계속 기록한다.
          motor->brake_dist_raw = abs(raw - motor->start_raw);

          if (motor->phase_ticks >= motor->soft_ticks)
          {
            if (motor->brake_dist_raw < raw_tolerance)
              motor->brake_dist_raw = raw_tolerance;

            motor->state       = MOTOR_STATE_CRUISE;
            motor->phase_ticks = 0;
          }
        }
        break;

      case MOTOR_STATE_CRUISE:
        {
          motor->speed = motor->target_speed;

          if (raw_diff <= motor->brake_dist_raw)
          {
            if (motor->brake_dist_raw < raw_tolerance)
              motor->brake_dist_raw = raw_tolerance;

            motor->state = MOTOR_STATE_SOFT_STOP;
          }
        }
        break;

      case MOTOR_STATE_SOFT_STOP:
        {
          if (raw_diff <= raw_tolerance)
          {
            linearMtResetMotor(i);
            continue;
          }
          motor->speed = CalcSoftStopSpeed(raw_diff, motor->brake_dist_raw, motor->target_speed,
                                           MOTOR_MIN_SPEED, MOTOR_MIN_OPERATING_SPEED, MOTOR_MAX_SPEED);
        }
        break;
    }

    applyPwmOutput(i, motor->direction, motor->speed);
  }
}

/* swtimer 콜백 */
static void linearMtControlTimerCallback(void *arg)
{
  (void)arg;

  if (!is_init)
    return;

  linearMtTickProcess();
}

bool linearMtInit(void)
{
  if (!adcIsInit())
    return false;

  is_init = true;

  for (uint8_t motor_index = 0; motor_index < MAX_MOTOR; motor_index++)
  {
    hampelInit(&ctr_hampel_tbl[motor_index], FILTER_SAMPLE_NUM);
    hampelInit(&read_hampel_tbl[motor_index], FILTER_SAMPLE_NUM);

    motor_cal_tbl[motor_index].adc_min   = MOTOR_ADC_MIN;
    motor_cal_tbl[motor_index].adc_max   = MOTOR_ADC_MAX;
    motor_cal_tbl[motor_index].adc_range = MOTOR_ADC_MAX - MOTOR_ADC_MIN;
    if (motor_cal_tbl[motor_index].adc_range <= 0)
      motor_cal_tbl[motor_index].adc_range = 1;

    motor_runtime_t *motor = &motor_runtime_tbl[motor_index];
    motor_cal_t     *cal   = &motor_cal_tbl[motor_index];

    int32_t raw = adcRead(motor_hw_tbl[motor_index].adc_ch);
    raw         = hampelFilter(&ctr_hampel_tbl[motor_index], raw, FILTER_SAMPLE_NUM, HAMPEL_THRESHOLD);

    motor->prev_raw   = raw;
    motor->angle      = AngleFromRaw(cal->adc_min, cal->adc_max, cal->adc_range,
                                     ANGLE_MIN, ANGLE_MAX, raw);
    motor->prev_angle = motor->angle;

    motor->speed         = 0;
    motor->pending_speed = MOTOR_MAX_SPEED;
    motor->target_speed  = MOTOR_MAX_SPEED;
    motor->target_angle  = motor->angle;

    motor->state          = MOTOR_STATE_IDLE;
    motor->direction      = MOTOR_DIR_STOP;
    motor->is_running     = false;
    motor->is_direct_mode = false;

    motor->soft_ticks  = 0;
    motor->phase_ticks = 0;

    motor->move_elapsed_ticks = 0;
    motor->move_timeout_ticks = SecToTicks((uint16_t)MOTOR_DEFAULT_TIMEOUT_SEC, MOTOR_CONTROL_PERIOD_MS);

    motor->start_raw      = 0;
    motor->brake_dist_raw = 0;

    stall_prev_raw_tbl[motor_index]     = motor->prev_raw;
    stall_stable_ticks_tbl[motor_index] = 0;
    stall_hold_ticks_tbl[motor_index]   = 0;

    applyPwmOutput(motor_index, MOTOR_DIR_STOP, 0);
  }

#ifdef _USE_HW_CLI
  cliAdd("motor", cliLinearMt);
#endif

#ifdef _USE_HW_SWTIMER
  control_timer_handle = swtimerGetHandle();
  if (control_timer_handle >= 0)
  {
    swtimerSet(control_timer_handle,
               MOTOR_CONTROL_PERIOD_MS,
               LOOP_TIME,
               linearMtControlTimerCallback,
               NULL);
    swtimerStart(control_timer_handle);
    is_control_timer_running = true;
  }
#endif

  return true;
}

void linearMtUpdate(void)
{
  // no-op
}

int32_t linearMtGetRaw(uint8_t motor_index)
{
  if (!is_init || motor_index >= MAX_MOTOR)
    return 0;

  int32_t raw = adcRead(motor_hw_tbl[motor_index].adc_ch);
  raw         = hampelFilter(&read_hampel_tbl[motor_index], raw, FILTER_SAMPLE_NUM, HAMPEL_THRESHOLD);
  return raw;
}

uint8_t linearMtGetAngle(uint8_t motor_index)
{
  if (!is_init || motor_index >= MAX_MOTOR)
    return ANGLE_MIN;

  motor_cal_t *cal = &motor_cal_tbl[motor_index];
  int32_t      raw = linearMtGetRaw(motor_index);

  return AngleFromRaw(cal->adc_min, cal->adc_max, cal->adc_range,
                      ANGLE_MIN, ANGLE_MAX, raw);
}

void linearMtSetSpeed(uint8_t motor_index, uint8_t speed)
{
  if (!is_init || motor_index >= MAX_MOTOR)
    return;

  if (speed > MOTOR_MAX_SPEED)
    speed = MOTOR_MAX_SPEED;

  uint32_t primask                             = enterCriticalSection();
  motor_runtime_tbl[motor_index].pending_speed = speed;
  exitCriticalSection(primask);
}

uint8_t linearMtGetSpeed(uint8_t motor_index)
{
  if (!is_init || motor_index >= MAX_MOTOR)
    return 0;

  return motor_runtime_tbl[motor_index].speed;
}

void linearMtSetSoftTime(uint8_t motor_index, uint32_t soft_time_ms)
{
  if (!is_init || motor_index >= MAX_MOTOR)
    return;

  uint16_t soft_ticks = (uint16_t)(soft_time_ms / MOTOR_CONTROL_PERIOD_MS);

  uint32_t primask                           = enterCriticalSection();
  motor_runtime_tbl[motor_index].soft_ticks  = soft_ticks;
  motor_runtime_tbl[motor_index].phase_ticks = 0;
  exitCriticalSection(primask);
}

uint32_t linearMtGetSoftTime(uint8_t motor_index)
{
  if (!is_init || motor_index >= MAX_MOTOR)
    return 0;

  return (uint32_t)motor_runtime_tbl[motor_index].soft_ticks * MOTOR_CONTROL_PERIOD_MS;
}

void linearMtSetMoveTimeoutSec(uint8_t motor_index, uint16_t timeout_sec)
{
  if (!is_init || motor_index >= MAX_MOTOR)
    return;

  if (timeout_sec < 1) timeout_sec = 1;
  if (timeout_sec > (uint16_t)MOTOR_TIMEOUT_MAX_SEC) timeout_sec = (uint16_t)MOTOR_TIMEOUT_MAX_SEC;

  uint32_t primask = enterCriticalSection();

  motor_runtime_t *motor    = &motor_runtime_tbl[motor_index];
  motor->move_timeout_ticks = SecToTicks(timeout_sec, MOTOR_CONTROL_PERIOD_MS);
  motor->move_elapsed_ticks = 0;

  exitCriticalSection(primask);
}

uint16_t linearMtGetMoveTimeoutSec(uint8_t motor_index)
{
  if (!is_init || motor_index >= MAX_MOTOR)
    return 0;

  return TicksToSec(motor_runtime_tbl[motor_index].move_timeout_ticks, MOTOR_CONTROL_PERIOD_MS);
}

bool linearMtSetAngle(uint8_t motor_index, uint8_t target_angle)
{
  if (!is_init || motor_index >= MAX_MOTOR)
    return false;

  target_angle = clampU8(target_angle, ANGLE_MIN, ANGLE_MAX);

  uint32_t primask = enterCriticalSection();

  motor_runtime_t *motor = &motor_runtime_tbl[motor_index];
  motor->is_direct_mode  = false;
  motor->target_angle    = target_angle;

  if (motor->angle != motor->target_angle)
  {
    motor->target_speed       = motor->pending_speed;
    motor->state              = MOTOR_STATE_IDLE;
    motor->phase_ticks        = 0;
    motor->is_running         = true;
    motor->move_elapsed_ticks = 0;

    stall_stable_ticks_tbl[motor_index] = 0;
    stall_hold_ticks_tbl[motor_index]   = 0;
    stall_prev_raw_tbl[motor_index]     = motor->prev_raw;

    motor->prev_angle = motor->angle;
  }
  else
  {
    linearMtResetMotor(motor_index);
  }

  exitCriticalSection(primask);

  return motor->is_running;
}

bool linearMtSetRawTarget(uint8_t motor_index, int32_t target_raw)
{
  if (!is_init || motor_index >= MAX_MOTOR)
    return false;

  motor_cal_t *cal = &motor_cal_tbl[motor_index];

  if (target_raw < cal->adc_min) target_raw = cal->adc_min;
  if (target_raw > cal->adc_max) target_raw = cal->adc_max;

  uint8_t target_angle = AngleFromRaw(cal->adc_min, cal->adc_max, cal->adc_range,
                                      ANGLE_MIN, ANGLE_MAX, target_raw);
  return linearMtSetAngle(motor_index, target_angle);
}

uint8_t linearMtGetState(uint8_t motor_index)
{
  if (!is_init || motor_index >= MAX_MOTOR)
    return 0;

  return (uint8_t)motor_runtime_tbl[motor_index].state;
}

void linearMtStop(uint8_t motor_index)
{
  if (!is_init || motor_index >= MAX_MOTOR)
    return;

  uint32_t primask = enterCriticalSection();
  linearMtResetMotor(motor_index);
  exitCriticalSection(primask);
}

void linearMtSoftStop(uint8_t motor_index)
{
  if (!is_init || motor_index >= MAX_MOTOR)
    return;

  uint32_t primask = enterCriticalSection();

  motor_runtime_t *motor = &motor_runtime_tbl[motor_index];
  motor_cal_t     *cal   = &motor_cal_tbl[motor_index];

  if (!motor->is_running)
  {
    exitCriticalSection(primask);
    return;
  }

  if (motor->soft_ticks == 0)
  {
    linearMtResetMotor(motor_index);
    exitCriticalSection(primask);
    return;
  }

  int32_t target_raw = RawFromAngle(cal->adc_min, cal->adc_max, cal->adc_range,
                                    ANGLE_MIN, ANGLE_MAX, motor->target_angle);
  int32_t diff       = absI32(motor->prev_raw - target_raw);
  int32_t tol_raw    = RawTolerance1deg(cal->adc_range, ANGLE_MAX);

  if (diff < tol_raw) diff = tol_raw;

  motor->brake_dist_raw = diff;
  motor->state          = MOTOR_STATE_SOFT_STOP;

  exitCriticalSection(primask);
}

void linearMtCalibrate(uint8_t motor_index, int32_t adc_min, int32_t adc_max)
{
  if (!is_init || motor_index >= MAX_MOTOR)
    return;

  if (adc_max <= adc_min)
    return;

  uint32_t primask = enterCriticalSection();

  motor_cal_tbl[motor_index].adc_min   = adc_min;
  motor_cal_tbl[motor_index].adc_max   = adc_max;
  motor_cal_tbl[motor_index].adc_range = adc_max - adc_min;
  if (motor_cal_tbl[motor_index].adc_range <= 0)
    motor_cal_tbl[motor_index].adc_range = 1;

  motor_runtime_t *motor = &motor_runtime_tbl[motor_index];

  // 캘리브 후 현재 prev_raw 기준 angle 갱신
  motor->angle      = AngleFromRaw(motor_cal_tbl[motor_index].adc_min,
                                   motor_cal_tbl[motor_index].adc_max,
                                   motor_cal_tbl[motor_index].adc_range,
                                   ANGLE_MIN, ANGLE_MAX, motor->prev_raw);
  motor->prev_angle = motor->angle;

  linearMtResetMotor(motor_index);

  exitCriticalSection(primask);
}

void linearMtSetAdcMin(uint8_t motor_index, int32_t adc_min)
{
  if (!is_init || motor_index >= MAX_MOTOR)
    return;

  int32_t adc_max = motor_cal_tbl[motor_index].adc_max;

  if ((adc_max - adc_min) < MOTOR_CAL_MIN_DIFFERENCE)
    return;

  linearMtCalibrate(motor_index, adc_min, adc_max);
}

void linearMtSetAdcMax(uint8_t motor_index, int32_t adc_max)
{
  if (!is_init || motor_index >= MAX_MOTOR)
    return;

  int32_t adc_min = motor_cal_tbl[motor_index].adc_min;

  if ((adc_max - adc_min) < MOTOR_CAL_MIN_DIFFERENCE)
    return;

  linearMtCalibrate(motor_index, adc_min, adc_max);
}

void linearMtSetDirect(uint8_t motor_index, uint8_t direction, uint8_t speed_pct)
{
  if (!is_init || motor_index >= MAX_MOTOR)
    return;

  motor_dir_t new_dir = MOTOR_DIR_STOP;

  if (direction == 1) new_dir = MOTOR_DIR_FORWARD;
  if (direction == 2) new_dir = MOTOR_DIR_REVERSE;

  if (speed_pct > MOTOR_MAX_SPEED)
    speed_pct = MOTOR_MAX_SPEED;

  uint32_t primask = enterCriticalSection();

  motor_runtime_t *motor = &motor_runtime_tbl[motor_index];

  motor->is_direct_mode = (new_dir != MOTOR_DIR_STOP && speed_pct > 0);
  motor->is_running     = motor->is_direct_mode;

  motor->direction          = new_dir;
  motor->target_speed       = speed_pct;
  motor->speed              = speed_pct;
  motor->move_elapsed_ticks = 0;

  stall_stable_ticks_tbl[motor_index] = 0;
  stall_hold_ticks_tbl[motor_index]   = 0;
  stall_prev_raw_tbl[motor_index]     = motor->prev_raw;

  motor->target_angle = motor->angle;
  motor->state        = MOTOR_STATE_CRUISE;
  motor->phase_ticks  = 0;

  exitCriticalSection(primask);

  applyPwmOutput(motor_index, new_dir, speed_pct);
}

/**
 * @brief FLASH  SAVE/LOAD
 */
bool linearMtSaveAdc(uint8_t motor_index, uint32_t address)
{
  if (!is_init || motor_index >= MAX_MOTOR)
    return false;

#ifndef _USE_HW_SPI_FLASH
  (void)address;
  return false;
#else
  if (!spiFlashIsInit())
  {
    if (!spiFlashInit())
      return false;
  }

  // Flash는 오래 걸리니 값만 짧게 스냅샷
  int32_t  adc_min;
  int32_t  adc_max;
  uint16_t timeout_sec;

  uint32_t primask = enterCriticalSection();
  adc_min          = motor_cal_tbl[motor_index].adc_min;
  adc_max          = motor_cal_tbl[motor_index].adc_max;
  timeout_sec      = (uint16_t)linearMtGetMoveTimeoutSec(motor_index);
  exitCriticalSection(primask);

  motor_config_flash_t cfg;
  cfg.magic_number = FLASH_MAGIC_NUMBER;
  cfg.timeout_sec  = timeout_sec;
  cfg.reserved0    = 0;
  cfg.adc_min      = adc_min;
  cfg.adc_max      = adc_max;
  cfg.reserved1    = 0;

  cfg.crc16 = calcCrc16(&cfg, (uint32_t)offsetof(motor_config_flash_t, crc16));

  if (!spiFlashErase(address, sizeof(cfg)))
    return false;

  if (!spiFlashWrite(address, (uint8_t *)&cfg, sizeof(cfg)))
    return false;

  return true;
#endif
}

bool linearMtLoadAdc(uint8_t motor_index, uint32_t address)
{
  if (!is_init || motor_index >= MAX_MOTOR)
    return false;

#ifndef _USE_HW_SPI_FLASH
  (void)address;
  return false;
#else
  if (!spiFlashIsInit())
  {
    if (!spiFlashInit())
      return false;
  }

  motor_config_flash_t cfg;

  if (!spiFlashRead(address, (uint8_t *)&cfg, sizeof(cfg)))
    return false;

  if (cfg.magic_number != FLASH_MAGIC_NUMBER)
    return false;

  uint16_t crc_calc = calcCrc16(&cfg, (uint32_t)offsetof(motor_config_flash_t, crc16));
  if (crc_calc != cfg.crc16)
    return false;

  if (cfg.adc_max <= cfg.adc_min)
    return false;

  if ((cfg.adc_max - cfg.adc_min) < MOTOR_CAL_MIN_DIFFERENCE)
    return false;

  // 적용 (캘리브는 내부에서 stop 포함)
  linearMtCalibrate(motor_index, cfg.adc_min, cfg.adc_max);

  if (cfg.timeout_sec >= 1)
  {
    linearMtSetMoveTimeoutSec(motor_index, cfg.timeout_sec);
  }

  return true;
#endif
}

void linearMtFactoryReset(uint8_t motor_index)
{
  if (!is_init || motor_index >= MAX_MOTOR)
    return;

  linearMtStop(motor_index);
  linearMtCalibrate(motor_index, MOTOR_ADC_MIN, MOTOR_ADC_MAX);
  linearMtSetSoftTime(motor_index, 0);
  linearMtSetMoveTimeoutSec(motor_index, (uint16_t)MOTOR_DEFAULT_TIMEOUT_SEC);
  linearMtSetSpeed(motor_index, MOTOR_MAX_SPEED);
}

/* ========================= CLI ========================= */
#ifdef _USE_HW_CLI
static void cliLinearMt(cli_args_t *args)
{
  bool ret = false;

  if (args->argc == 1 && args->isStr(0, "info"))
  {
    cliPrintf("init         : %d\n", is_init);
    cliPrintf("angle        : %d deg\n", motor_runtime_tbl[0].angle);
    cliPrintf("target_angle : %d deg\n", motor_runtime_tbl[0].target_angle);
    cliPrintf("speed        : %d\n", motor_runtime_tbl[0].speed);
    cliPrintf("pending_speed: %d\n", motor_runtime_tbl[0].pending_speed);
    cliPrintf("target_speed : %d\n", motor_runtime_tbl[0].target_speed);
    cliPrintf("direction    : %d\n", motor_runtime_tbl[0].direction);
    cliPrintf("running      : %d\n", motor_runtime_tbl[0].is_running);
    cliPrintf("direct_mode  : %d\n", motor_runtime_tbl[0].is_direct_mode);
    cliPrintf("soft_time    : %lu ms\n", (unsigned long)linearMtGetSoftTime(0));
    cliPrintf("timeout_sec  : %u sec\n", (unsigned int)linearMtGetMoveTimeoutSec(0));
    cliPrintf("state        : %d\n", motor_runtime_tbl[0].state);
    cliPrintf("prev_raw     : %ld\n", (long)motor_runtime_tbl[0].prev_raw);
    cliPrintf("adc_min      : %ld\n", (long)motor_cal_tbl[0].adc_min);
    cliPrintf("adc_max      : %ld\n", (long)motor_cal_tbl[0].adc_max);
    cliPrintf("adc_range    : %ld\n", (long)motor_cal_tbl[0].adc_range);
    ret = true;
  }

  if (args->argc == 1 && args->isStr(0, "show"))
  {
    cliGui()->showCursor(false);
    while (cliKeepLoop())
    {
      cliPrintf("ANGLE:%02d TAR:%02d SPD:%02d PEND:%02d TSPD:%02d DIR:%d RUN:%d DIRECT:%d RAW:%04ld STATE:%d TMO:%u\n",
                motor_runtime_tbl[0].angle,
                motor_runtime_tbl[0].target_angle,
                motor_runtime_tbl[0].speed,
                motor_runtime_tbl[0].pending_speed,
                motor_runtime_tbl[0].target_speed,
                motor_runtime_tbl[0].direction,
                motor_runtime_tbl[0].is_running,
                motor_runtime_tbl[0].is_direct_mode,
                (long)motor_runtime_tbl[0].prev_raw,
                motor_runtime_tbl[0].state,
                (unsigned int)linearMtGetMoveTimeoutSec(0));
      delay(50);
      cliPrintf("\x1B[%dA", 1);
    }
    cliPrintf("\x1B[%dB", 1);
    cliGui()->showCursor(true);
    ret = true;
  }

  if (args->argc == 1 && args->isStr(0, "log"))
  {
    cliGui()->showCursor(false);
    while (cliKeepLoop())
    {
      cliPrintf("STATE:%d ANGLE:%02d TAR:%02d SPD:%02d DIR:%d PWM:%03d RAW:%04ld ELAP:%u/%u\n",
                motor_runtime_tbl[0].state,
                motor_runtime_tbl[0].angle,
                motor_runtime_tbl[0].target_angle,
                motor_runtime_tbl[0].speed,
                motor_runtime_tbl[0].direction,
                (uint16_t)motor_runtime_tbl[0].speed * MAX_PWM_VALUE / MOTOR_MAX_SPEED,
                (long)motor_runtime_tbl[0].prev_raw,
                (unsigned int)motor_runtime_tbl[0].move_elapsed_ticks,
                (unsigned int)motor_runtime_tbl[0].move_timeout_ticks);
      delay(MOTOR_CONTROL_PERIOD_MS);
    }
    cliGui()->showCursor(true);
    ret = true;
  }

  if (args->argc == 4 && args->isStr(0, "set"))
  {
    uint8_t  angle_req     = (uint8_t)args->getData(1);
    uint8_t  speed_req     = (uint8_t)args->getData(2);
    uint32_t soft_time_req = (uint32_t)args->getData(3);

    if (angle_req > ANGLE_MAX)
    {
      cliPrintf("angle range : 0~%d\n", ANGLE_MAX);
    }
    else if (speed_req > MOTOR_MAX_SPEED)
    {
      cliPrintf("speed range : 0~%d\n", MOTOR_MAX_SPEED);
    }
    else
    {
      linearMtSetSoftTime(0, soft_time_req);
      linearMtSetSpeed(0, speed_req);
      linearMtSetAngle(0, angle_req);
      cliPrintf("target : %d deg, speed : %d, soft_time : %lu ms\n",
                angle_req, speed_req, (unsigned long)soft_time_req);
    }
    ret = true;
  }

  if (args->argc == 4 && args->isStr(0, "raw"))
  {
    int32_t  raw_target    = (int32_t)args->getData(1);
    uint8_t  speed_req     = (uint8_t)args->getData(2);
    uint32_t soft_time_req = (uint32_t)args->getData(3);

    if (speed_req > MOTOR_MAX_SPEED)
    {
      cliPrintf("speed range : 0~%d\n", MOTOR_MAX_SPEED);
    }
    else
    {
      linearMtSetSoftTime(0, soft_time_req);
      linearMtSetSpeed(0, speed_req);

      bool started = linearMtSetRawTarget(0, raw_target);

      cliPrintf("raw_target : %ld, speed : %d, soft_time : %lu ms, started : %d\n",
                (long)raw_target,
                speed_req,
                (unsigned long)soft_time_req,
                started);
    }
    ret = true;
  }

  if (args->argc == 3 && args->isStr(0, "direct"))
  {
    uint8_t direction = (uint8_t)args->getData(1);
    uint8_t speed     = (uint8_t)args->getData(2);

    linearMtSetDirect(0, direction, speed);
    cliPrintf("direct: dir=%d speed=%d\n", direction, speed);
    ret = true;
  }

  if (args->argc == 1 && args->isStr(0, "stop"))
  {
    linearMtStop(0);
    cliPrintf("stopped\n");
    ret = true;
  }

  if (args->argc == 3 && args->isStr(0, "cal"))
  {
    int32_t adc_min = (int32_t)args->getData(1);
    int32_t adc_max = (int32_t)args->getData(2);

    if (adc_min >= adc_max)
    {
      cliPrintf("error: adc_min(%ld) must be less than adc_max(%ld)\n",
                (long)adc_min, (long)adc_max);
    }
    else
    {
      linearMtCalibrate(0, adc_min, adc_max);
      bool saved = linearMtSaveAdc(0, MOTOR_CAL_SLAVE_ADDR);
      cliPrintf("calibrated: adc_min=%ld, adc_max=%ld, range=%ld, saved=%d\n",
                (long)adc_min, (long)adc_max, (long)(adc_max - adc_min), saved);
    }
    ret = true;
  }

  if (args->argc == 1 && args->isStr(0, "save"))
  {
    bool ok = linearMtSaveAdc(0, MOTOR_CAL_SLAVE_ADDR);
    cliPrintf("save config: %s\n", ok ? "ok" : "fail");
    ret = true;
  }


  if (args->argc == 2 && args->isStr(0, "timeout"))
  {
    uint16_t timeout_sec = (uint16_t)args->getData(1);
    linearMtSetMoveTimeoutSec(0, timeout_sec);
    cliPrintf("timeout set : %u sec\n", (unsigned int)linearMtGetMoveTimeoutSec(0));
    ret = true;
  }

  if (args->argc == 1 && args->isStr(0, "reset"))
  {
    linearMtFactoryReset(0);
    cliPrintf("factory reset done. rebooting...\n");
    delay(50);
    resetToReset();
    ret = true;
  }

  if (!ret)
  {
    cliPrintf("motor info\n");
    cliPrintf("motor show\n");
    cliPrintf("motor log\n");
    cliPrintf("motor set      <angle(0~%d)> <speed(0~%d)> <soft_time(ms)>\n", ANGLE_MAX, MOTOR_MAX_SPEED);
    cliPrintf("motor raw      <adc_raw> <speed(0~%d)> <soft_time(ms)>\n", MOTOR_MAX_SPEED);
    cliPrintf("motor direct   <dir(0/1/2)> <speed(0~%d)>\n", MOTOR_MAX_SPEED);
    cliPrintf("motor stop\n");
    cliPrintf("motor cal      <adc_min> <adc_max>\n");
    cliPrintf("motor save\n");
    cliPrintf("motor timeout  [sec]\n");
    cliPrintf("motor reset\n");
  }
}
#endif /* _USE_HW_CLI */
