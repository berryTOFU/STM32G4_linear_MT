#ifndef UTIL_H_
#define UTIL_H_


#ifdef __cplusplus
 extern "C" {
#endif


#include "def.h"


uint32_t utilConvert8ToU32 (uint8_t *p_data);
uint16_t utilConvert8ToU16 (uint8_t *p_data);

void utilUpdateCrc(uint16_t *p_crc_cur, uint8_t data_in);
uint16_t calcCrc16(const uint8_t *data, uint32_t length);
uint8_t clampU8(uint8_t value, uint8_t low, uint8_t high);
int32_t absI32(int32_t value);


float smoothstep(float t);

#ifdef __cplusplus
}
#endif


#endif 