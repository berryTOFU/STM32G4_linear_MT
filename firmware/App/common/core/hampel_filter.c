#include "hampel_filter.h"
#include <stdlib.h>

// 1.4826 스케일 팩터 정수 근사: × 1483 / 1000
// threshold = HAMPEL_THRESHOLD × MAD × 1.4826
#define MAD_SCALE_NUM   1483u
#define MAD_SCALE_DEN   1000u

// MAD=0 일 때 정상 ADC 노이즈까지 기각되는 현상 방지용 하한
#define THRESHOLD_MIN   5

static void    sortBuf         (int32_t *arr, uint8_t len);
static int32_t calcMedianAndMAD(const int32_t *buf, uint8_t len, int32_t *out_mad);

/**
 * @brief Hampel 필터 상태 초기화
 *
 * @param hampel    Hampel_t 인스턴스
 * @param win_size  윈도우 크기 (호출자가 넘겨줄 샘플 갯수)
 */
void hampelInit(Hampel_t *hampel, uint8_t win_size)
{
  // win_size 버퍼 최대 크기를 초과하면 최대값으로 클램프
  uint8_t safe_win = (win_size <= HAMPEL_WIN_MAX) ? win_size : HAMPEL_WIN_MAX;

  // 버퍼 초기화
  for (uint8_t i = 0; i < safe_win; i++)
  {
    hampel->buf[i] = 0;
  }

  // 누적 샘플 수 초기화
  hampel->count      = 0;
  // 직전 유효값을 초기화
  hampel->last_valid = 0;
}

void hampelReset(Hampel_t *hampel, uint8_t win_size)
{
  // win_size 버퍼 최대 크기를 초과하면 최대값으로 클램프
  uint8_t safe_win = (win_size <= HAMPEL_WIN_MAX) ? win_size : HAMPEL_WIN_MAX;

  // 버퍼 초기화
  for (uint8_t i = 0; i < safe_win; i++)
  {
    hampel->buf[i] = 0;
  }

  // 누적 샘플 수 초기화
  hampel->count      = 0;
  // 직전 유효값을 초기화
  hampel->last_valid = 0;
}


/**
 * @brief Hampel 필터 적용
 *
 * @param hampel     Hampel_t 인스턴스
 * @param sample     필터링할 raw 값
 * @param win_size   윈도우 크기 (HAMPEL_WIN_MAX 이하)
 * @param threshold  이상치 판정 배율 (권장 3)
 * @return           필터링된 값
 */
int32_t hampelFilter(Hampel_t *hampel, int32_t sample, uint8_t win_size, uint8_t threshold)
{
  uint8_t safe_win = (win_size <= HAMPEL_WIN_MAX) ? win_size : HAMPEL_WIN_MAX;
 
  // 버퍼는 항상 데이터를 갱신한다.
  uint8_t buf_idx      = (uint8_t)(hampel->count % safe_win);
  // 버퍼에 분석할 데이터를 넣는다.
  hampel->buf[buf_idx] = sample;
  hampel->count       += 1;
 
  // 호출자가 요청한 버퍼 사이즈만큼의 데이터가 없을 경우, raw값을 그대로 반환한다.
  if (hampel->count <= safe_win)
  {
    hampel->last_valid = sample;
    return sample;
  }
 
  // median과 MAD를 한 번의 정렬로 계산한다.
  int32_t mad;
  int32_t median = calcMedianAndMAD(hampel->buf, safe_win, &mad);
 
  // MAD를 표준편차 단위로 환산하여 이상치 판정 기준값을 계산한다.
  // thres = threshold × MAD × 1.4826
  int32_t thres = (int32_t)threshold * mad * MAD_SCALE_NUM / MAD_SCALE_DEN;
 
  // 특정 기준 이하의 스파이크는 허용한다.
  if (thres < THRESHOLD_MIN)
    thres = THRESHOLD_MIN;
 
  // 정상 데이터 기준에서 얼마나 벗어난 데이터인지 판별하여, 스파이크라고 판단할 경우 받지않는다.
  if (abs(sample - median) > thres)
    return hampel->last_valid;
 
  // 정상 데이터일 경우 샘플을 허용한다.
  hampel->last_valid = sample;
  return sample;
}

/**
 * @brief 버퍼를 오름차순 정렬 (삽입 정렬)
 */
static void sortBuf(int32_t *arr, uint8_t len)
{
  for (uint8_t sort_idx = 1u; sort_idx < len; sort_idx++)
  {
    int32_t cur_val  = arr[sort_idx];
    int8_t  cmp_idx  = (int8_t)(sort_idx - 1u);

    while (cmp_idx >= 0 && arr[(uint8_t)cmp_idx] > cur_val)
    {
      arr[(uint8_t)(cmp_idx + 1u)] = arr[(uint8_t)cmp_idx];
      cmp_idx--;
    }
    arr[(uint8_t)(cmp_idx + 1u)] = cur_val;
  }
}

/**
 * @brief median과 MAD를 한 번의 정렬로 계산
 *
 *  기존에는 calcMedian / calcMAD 각각 정렬을 2회 수행했음.
 *  1회 정렬로 median을 구한 뒤, 같은 정렬 버퍼를 재활용해
 *  편차 배열을 만들고 다시 정렬하여 MAD를 구함.
 *  → 정렬 2회 → 2회 유지하되 버퍼 복사를 1회로 줄임.
 *
 * @param buf      원본 버퍼
 * @param len      버퍼 길이
 * @param out_mad  MAD 출력 포인터
 * @return         median 값
 */
static int32_t calcMedianAndMAD(const int32_t *buf, uint8_t len, int32_t *out_mad)
{
  int32_t tmp[HAMPEL_WIN_MAX];

  // 버퍼 복사 (1회)
  for (uint8_t copy_idx = 0u; copy_idx < len; copy_idx++)
    tmp[copy_idx] = buf[copy_idx];

  // 1차 정렬 → median 계산
  sortBuf(tmp, len);
  int32_t median = tmp[len / 2u];

  // 편차 계산 (tmp 재활용)
  for (uint8_t dev_idx = 0u; dev_idx < len; dev_idx++)
    tmp[dev_idx] = abs(buf[dev_idx] - median);

  // 2차 정렬 → MAD 계산
  sortBuf(tmp, len);
  *out_mad = tmp[len / 2u];

  return median;
}