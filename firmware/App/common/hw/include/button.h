#ifndef BUTTON_H_
#define BUTTON_H_


#ifdef __cplusplus
extern "C" {
#endif

#include "hw_def.h"

#ifdef _USE_HW_BUTTON

#define BUTTON_MAX_CH       HW_BUTTON_MAX_CH

// 대리님 추천
#ifdef _USE_HW_BUTTON
    
// 1
#define INPUT_SWITCH_PIN              GPIO_PIN_4
#define INPUT_SWITCH_PORT             GPIOA
#define INPUT_SWITCH_GPIO_CLK_EN()    __HAL_RCC_GPIOA_CLK_ENABLE();

// 2 LIMIT 0
#define LIMIT_0_PIN                   GPIO_PIN_1
#define LIMIT_0_PORT                  GPIOB
#define LIMIT_0_GPIO_CLK_EN()        __HAL_RCC_GPIOB_CLK_ENABLE();

// 3 LIMIT 1
#define LIMIT_1_PIN                   GPIO_PIN_2
#define LIMIT_1_PORT                  GPIOB
#define LIMIT_1_GPIO_CLK_EN()

// 2 
#define DIP_0_PIN                     GPIO_PIN_14
#define DIP_0_PORT                    GPIOB
#define DIP_0_GPIO_CLK_EN()          

// 3
#define DIP_1_PIN                     GPIO_PIN_15
#define DIP_1_PORT                    GPIOB
#define DIP_1_GPIO_CLK_EN()
  
// 4
#define DIP_2_PIN                     GPIO_PIN_8
#define DIP_2_PORT                    GPIOA
#define DIP_2_GPIO_CLK_EN()
    
#endif

typedef struct
{
  bool is_init;
  uint8_t level;
  uint8_t index;

  bool pressed_event[BUTTON_MAX_CH];
  bool released_event[BUTTON_MAX_CH];
  bool repeat_event[BUTTON_MAX_CH];
} button_event_t;


bool     buttonInit(void);
bool     buttonGetPressed(uint8_t ch);
uint32_t buttonGetData(void);

uint32_t buttonGetPressedTime(uint8_t ch);
uint8_t  buttonGetPressedCount(void);

bool     buttonGetReleased(uint8_t ch);
uint32_t buttonGetReleasedTime(uint8_t ch);

void     buttonSetRepeatTime(uint8_t ch, uint32_t detect_ms, uint32_t repeat_delay_ms, uint32_t repeat_ms);
uint32_t buttonGetRepeatCount(uint8_t ch);

const char *buttonGetName(uint8_t ch);

bool     buttonEventInit(button_event_t *p_event, uint8_t level);
bool     buttonEventClear(button_event_t *p_event);
bool     buttonEventGetPressed(button_event_t *p_event, uint8_t ch);
bool     buttonEventGetReleased(button_event_t *p_event, uint8_t ch);
uint32_t buttonEventGetRepeat(button_event_t *p_event, uint8_t ch);


#endif

#ifdef __cplusplus
}
#endif



#endif 