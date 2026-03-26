#ifndef LINEAR_MOTOR_H_
#define LINEAR_MOTOR_H_

#ifdef __cplusplus
extern "C"
{
#endif

#include "ap_def.h"
#include <stdbool.h>
#include <stdint.h>

#define USE_TEST_CASE             1

/**
 * @brief ADC 범위
 */
#define MOTOR_ADC_MAX             3878
#define MOTOR_ADC_MIN             207
#define MOTOR_ADC_RANGE           (MOTOR_ADC_MAX - MOTOR_ADC_MIN)

/**
 * @brief 각도 범위
 */
#define ANGLE_MIN                 0
#define ANGLE_MAX                 90
#define ANGLE_TOLERANCE           1 // 목표 도달 판정 허용 오차값 (도)

/**
 * @brief 모터 속도
 */
#define MOTOR_MAX_SPEED           100
#define MOTOR_MIN_SPEED           0

/**
 * @brief 모터가 실제로 회전을 시작하는 최소 속도.
 *        이 값 미만의 PWM으로는 모터가 동작하지 않음 (dead zone).
 */
#define MOTOR_MIN_OPERATING_SPEED 60


#define END_PUSH_TIME_MS        1000u
#define END_PUSH_TICKS          (END_PUSH_TIME_MS / MOTOR_CONTROL_PERIOD_MS)  // 100
#define END_PUSH_ANGLE_MARGIN   1u  // 0~1도, 89~90도
#define END_PUSH_SPEED          MOTOR_MIN_OPERATING_SPEED  // 60 권장

/**
 * @brief Calibration 관련 옵션
 */
#define MOTOR_CAL_SPEED           80
#define MOTOR_CAL_TIMEOUT         300
#define MOTOR_CAL_STALL_THRESHOLD 3
#define MOTOR_CAL_MIN_DIFFERENCE  10 // 모터의 ADC RANGE 저장 비교 기준

/**
 * @brief 모터 작동 Timeout Default
 */
#define MOTOR_DEFAULT_TIMEOUT_SEC   35u
#define MOTOR_TIMEOUT_MAX_SEC       1000u

/* ========================= stall detect ========================= */
/* 10ms tick 기준: 1초 = 100 ticks */
#define MOTOR_STALL_DIFF_TH_RAW     (2)       // raw 변화 <= 2면 변화 없음으로 간주
#define MOTOR_STALL_DETECT_MS       (1000u)   // 1초간 변화 없으면 stall
#define MOTOR_STALL_HOLD_MS         (1000u)   // stall 판정 후 1초 더 밀어줌

#define MOTOR_STALL_DETECT_TICKS    (MOTOR_STALL_DETECT_MS / MOTOR_CONTROL_PERIOD_MS) // 1초
#define MOTOR_STALL_HOLD_TICKS      (MOTOR_STALL_HOLD_MS   / MOTOR_CONTROL_PERIOD_MS)


/**
 * @brief Hample Indentifier 필터링 변수
 *
 * - "FILTER_SAMPLE_NUM"개 샘플의 중앙값인 MAD를 기반으로 이상치 판정하게 됨.
 *   그에대한 조율값은 모터의 헤더에서 정의
 *
 * 파라미터 근거 (실측 데이터 기반):
 *   FILTER_SAMPLE_NUM        5  :
 *   HAMPEL_THRESHOLD         3  : 정규분포 3σ 기준, 이동 중 정상 변화 미기각
 *
 * @details
 *  FILTER_SAMPLE_NUM : 필터 판단에 사용할 adc 샘플 갯수
 *  HAMPEL_THRESHOLD  : 중앙값 기준으로 ±몇 σ까지 정상으로 볼 것인가
 *
 *  1). 샘플이 들어있는 버퍼내 중위값을 산정한 뒤, 각 버퍼의 원소(샘플 데이터) 중위값과의 차이를 계산한다.
 *
 *      EX) [168, 169, 169, 170, 170, 170, 171, 171, 171, 172, 50]
 *          "중위값 : 170"
 *
 *  2). 계산된 중위값과의 차이를 "편차"라고 부르고, "편차"를 "정렬"하여 중앙값을 다시 한번 구한다. 이를 "MAD"라고 부름.
 *
 *      EX) 편차 : [2, 1, 1, 0, 0, 0, 1, 1, 1, 2, 120]
 *          정렬 : [0, 0, 0, 1, 1, 1, 1, 1, 2, 2, 120]
 *          MAD  : 1  ← 정렬된 편차의 중앙값 (11개 중 6번째)
 *
 *  3). "버퍼 안 샘플들이 평균적으로 중앙값에서 MAD 정도 떨어져 있다" 라는 정보를 토대로 이를 기준으로 삼으면 정상적인 데이터만 걸러낼 수 있다.
 *      계산 방법은 아래와 같은데 , 수학적으로 정규 분포를 따질때 "표준편차"를 환산하기 위한 "일관성 인수"가 필요한데 이는 "1.4826"의 값을 가진 상수이다.
 *
 *      threshold = HAMPEL_THRESHOLD × MAD × 1.4826
 *      위의 예시에 대한 계산을 진행하면,
 *      threshold = 3 * 1 * 1.4826 = 4.4478 이며 정수 4로 생각한다.
 *
 *      → 새 샘플이 중위값(170)에서 ±4 이상 벗어나면 스파이크로 판정
 *          → 50은 170에서 120 차이 → threshold(4) 초과 → 스파이크, 버림
 *          → 171은 170에서 1 차이  → threshold(4) 이내 → 정상, 통과
 */
#define FILTER_SAMPLE_NUM         5u
#define HAMPEL_THRESHOLD          3u

/**
 * @brief ADC 평균값을 위한 샘플 필요 수
 */
#define AVERAGE_SAMPLE_MIN_NUM    10

/**
 * @brief soft_time 미지정 시 이동거리 비례 계수 (ms/도)
 *        이동 각도 × 이 값 = 최소 soft_time
 *        예: 45도 × 10 = 450ms, 5도 × 10 = 50ms
 */
#define MOTOR_SOFT_TIME_PER_DEG   10

/**
 * @brief 모터 제어 주기
 */
#define MOTOR_CONTROL_PERIOD_MS   10

  // init & loop
  bool linearMtInit(void);
  void linearMtUpdate(void);

  // adc
  int32_t linearMtGetRaw(uint8_t ch);

  // speed
  void    linearMtSetSpeed(uint8_t ch, uint8_t speed);
  uint8_t linearMtGetSpeed(uint8_t ch);

  // angle
  bool    linearMtSetAngle(uint8_t ch, uint8_t target_angle);
  uint8_t linearMtGetAngle(uint8_t motor_idx);

  // soft time
  void     linearMtSetSoftTime(uint8_t ch, uint32_t soft_time);
  uint32_t linearMtGetSoftTime(uint8_t ch);

  // state
  uint8_t linearMtGetState(uint8_t ch);

  // action
  void linearMtStop(uint8_t ch);
  void linearMtSoftStop(uint8_t ch);
  void linearMtSetDirect(uint8_t ch, uint8_t direction, uint8_t speed_pct);
  bool linearMtSetRawTarget(uint8_t ch, int32_t target_raw);

  // calibration
  void linearMtSetAdcMin(uint8_t ch, int32_t adc_min);
  void linearMtSetAdcMax(uint8_t ch, int32_t adc_max);
  void linearMtCalibrate(uint8_t ch, int32_t adc_min, int32_t adc_max);

  // adc_range save & load to flash
  bool linearMtSaveAdc(uint8_t ch, uint32_t address);
  bool linearMtLoadAdc(uint8_t ch, uint32_t address);

  // timeout 상수 저장
  void     linearMtSetMoveTimeoutSec(uint8_t ch, uint16_t timeout_sec);
  uint16_t linearMtGetMoveTimeoutSec(uint8_t ch);

  void linearMtFactoryReset(uint8_t ch);

#ifdef __cplusplus
}
#endif

#endif
