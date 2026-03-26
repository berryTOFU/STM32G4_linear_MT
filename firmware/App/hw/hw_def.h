#ifndef HW_DEF_H_
#define HW_DEF_H_

#include "main.h"
#include "bsp.h"
#include "def.h"

/**
 * @brief Project
 */
#define _USE_HW_NVS

/**
 * @brief RESET
 */
#define _USE_HW_RESET
#define      HW_RESET_BOOT          1

/**
 * @brief RTC
 */
#define _USE_HW_RTC
#define      HW_RTC_BOOT_MODE       RTC_BKP_DR3
#define      HW_RTC_RESET_BITS      RTC_BKP_DR4

/**
 * @brief GPIO
 */
#define _USE_HW_GPIO
#define      HW_GPIO_MAX_CH         1

/**
 * @brief UART
 */
#define _USE_HW_UART
#define      HW_UART_MAX_CH         1
#define      HW_UART_CH_DEBUG       _DEF_UART1

/**
 * @brief cli
 */
#define _USE_HW_CLI
#define      HW_CLI_CMD_LIST_MAX    32
#define      HW_CLI_CMD_NAME_MAX    16
#define      HW_CLI_LINE_HIS_MAX    8
#define      HW_CLI_LINE_BUF_MAX    64

#define _USE_HW_CLI_GUI
#define      HW_CLI_GUI_WIDTH       80
#define      HW_CLI_GUI_HEIGHT      24
/**
 * @brief log
 */
#define _USE_HW_LOG
#define      HW_LOG_CH              _DEF_UART1
#define      HW_LOG_BOOT_BUF_MAX    1024
#define      HW_LOG_LIST_BUF_MAX    1024

/**
 * @brief button
 */
#define _USE_HW_BUTTON
#define      HW_BUTTON_MAX_CH       6

/**
 * @brief s/w timer
 */
#define _USE_HW_SWTIMER
#define      HW_SWTIMER_MAX_CH      8

/**
 * @brief adc
 */
#define _USE_HW_ADC                 
#define      HW_ADC_MAX_CH          MAX_ADC

/**
 * @brief pwm
 */
#define _USE_HW_PWM
#define      HW_PWM_MAX_CH          MAX_PWM

/**
 * @brief spi
 */
#define _USE_HW_SPI
#define      HW_SPI_MAX_CH          1

/**
 * @brief spi_flash
 */
#define _USE_HW_SPI_FLASH
#define      HW_SPI_FLASH_ADDR      0x90000000

/**
 * @brief can
 */
#define _USE_HW_CAN
#define      HW_CAN_MAX_CH          1
#define      HW_CAN_MSG_RX_BUF_MAX  32

/**
 * @brief File System
 */
#define _USE_HW_FS
#define      HW_FS_FLASH_OFFSET     0   
#define      HW_FS_MAX_SIZE         (8*1024*1024)

typedef enum
{
  MOTOR_PWM_A,
  MOTOR_PWM_B,
  MAX_PWM
} PwmPinName_t;

typedef enum
{
  MOTOR_ADC_CH,
  MAX_ADC
} AdcPinName_t;

typedef enum
{
  MOTOR_CH0,
  MAX_MOTOR
} MotorPinName_t;

#endif
