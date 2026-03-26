#ifndef HAMPEL_FILTER_H
#define HAMPEL_FILTER_H

#include <stdint.h>

/**
 * @brief Hampel Identifier — causal spike filter
 *
 * - 과거 win개 샘플의 median / MAD를 기반으로 이상치 판정
 * - 이상치 판정 시 직전 유효값 반환 (지연 없음)
 * - 버퍼는 이상치 포함 최근 샘플을 항상 유지 → 신호 추종 가능
 */

#define HAMPEL_WIN_MAX  32u

typedef struct
{
  int32_t  buf[HAMPEL_WIN_MAX]; // 링버퍼 (raw 샘플 보관)
  uint16_t count;               // 누적 샘플 수 (uint8_t 오버플로우 방지)
  int32_t  last_valid;          // 직전 유효 출력값
} Hampel_t;

void    hampelInit  (Hampel_t *h, uint8_t win);
void    hampelReset(Hampel_t *hampel, uint8_t win_size);
int32_t hampelFilter(Hampel_t *h, int32_t sample, uint8_t win, uint8_t threshold);

#endif 