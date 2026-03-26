#ifndef AP_DEF_H
#define AP_DEF_H

#include "hw.h"


/**
 * @brief MOTOR 제어 CAN
 */

// 기본적인 기능을 실행시킬 can id
#define MOTOR_CAN_ID_SEND_STATE     0x201
#define MOTOR_CAN_ID_SET_BASIC      0x202
#define MOTOR_CAN_ID_SET_STOP       0x203
#define MOTOR_CAN_ID_CAL_MIN        0x204
#define MOTOR_CAN_ID_CAL_MAX        0x205
#define MOTOR_CAN_ID_SET_DIRECT     0x206
#define MOTOR_CAN_ID_SET_RAW_TARGET 0x207

#define MOTOR_CAN_ID_SET_TIMEOUT    0x208  // timeout 설정
#define MOTOR_CAN_ID_FACTORY_RESET  0x209  // 공장초기화
#define MOTOR_CAN_ID_SAVE_CONFIG    0x20A  // 현재 설정 저장


/**
 * @brief 모터 관련 상수
 */
#define MOTOR_CH_0                  0

// Motor Flash (spi flash) : 외부 FLASH ADDRESS
#define MOTOR_CAL_SLAVE_ADDR        0x000000

// Motor 요청 도착신호가 안왔을때를 대비한 timeout
#define STATIC_TIME_OUT_SECOND      35
/**
 * @brief CAN 설정
 */
#define MOTOR_CAN_CH                _DEF_CH1
#define MOTOR_CAN_MODE              CAN_NORMAL
#define MOTOR_CAN_FRAME             CAN_CLASSIC
#define MOTOR_CAN_BAUD              CAN_500K
#define MOTOR_CAN_BAUD_DATA         CAN_500K

/**
 * @brief can tx 주기
 */
#define MOTOR_STATE_CAN_INTERVEL    100

#endif
