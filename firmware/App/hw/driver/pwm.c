#include "pwm.h"


#ifdef _USE_HW_PWM
#include "cli.h"

typedef struct
{
  TIM_HandleTypeDef *p_htim;
  const char        *p_name;
  PwmPinName_t       pin_def;
  uint32_t           channel;
  uint16_t           max_value;
} pwm_tbl_t;

#ifdef _USE_HW_PWM
static void cliPwm(cli_args_t *args);
static uint32_t pwmGetClk(void);
void HAL_TIM_MspPostInit(TIM_HandleTypeDef *htim);
#endif

static bool is_init = false;

static TIM_HandleTypeDef htim2;

static uint16_t pwm_duty[PWM_MAX_CH] = {0, };

static const pwm_tbl_t pwm_tbl[PWM_MAX_CH] =
{
  {&htim2, "motor_pwm_a", MOTOR_PWM_A, TIM_CHANNEL_1, MAX_PWM_VALUE},
  {&htim2, "motor_pwm_b", MOTOR_PWM_B, TIM_CHANNEL_2, MAX_PWM_VALUE},
};

static bool pwmInitTimer(void);

bool pwmInit(void)
{
  bool ret = true; 

  for (int i = 0; i < PWM_MAX_CH; i++)
  {
    if (i != (int)pwm_tbl[i].pin_def)
    {
      return false;
    }
  }

  if (pwmInitTimer() == false)
  {
    ret = false;
  }

  if (ret == true)
  {
    is_init = true;
  }

  #ifdef _USE_HW_CLI
  cliAdd("pwm", cliPwm);
  #endif

  if (is_init)
  {
    cliPrintf("[OK] pwmInit()\n");
  }
  else
  {
    cliPrintf("[NG] pwmInit()\n");
  }

  return ret;
}
/**
 * @brief 
 * 
 *   TIM2 구성:
 *   CH1 → 모터 PWM A  
 *   CH2 → 모터 PWM B  
 *   CH3 → ADC 트리거  (추가)
 * 
 *   CCR3 = ARR / 2 = 249
 *   → CNT=249 시점 (HIGH 구간 중간) 에 OC3REF 발생
 *   → TIM_TRGO_OC3REF 를 통해 ADC 트리거
 * 
 *   듀티 60~95% 기준:
 *   CCR1/2 = 299~474
 *   CCR3   = 249  → 항상 CCR1/2 보다 앞 → HIGH 구간에서 샘플링 보장
 * 
 * @note 
 *   이는 모터가 듀티비 60% 이상에서만 작동한다는 하드웨어적 포인트가 있기때문에,
 *   작동하는데 무리는 없지만 만약 0%~100%까지 유연한 작동을 필요로 할때 좋은 로직은 아님.
 */
static bool pwmInitTimer(void)
{
  TIM_ClockConfigTypeDef sClockSourceConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};
  TIM_OC_InitTypeDef sConfigOC = {0};

  htim2.Instance = TIM2;
  htim2.Init.Prescaler = 15;
  htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim2.Init.Period = 499;
  htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;

  if (HAL_TIM_Base_Init(&htim2) != HAL_OK)
  {
    return false;
  }

  sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
  if (HAL_TIM_ConfigClockSource(&htim2, &sClockSourceConfig) != HAL_OK)
  {
    return false;
  }

  if (HAL_TIM_PWM_Init(&htim2) != HAL_OK)
  {
    return false;
  }
  
  // ADC가 PWM의 HIGH 중앙에서 샘플링 할 수 있게 트리거를 빼준다. -> 이후 ADC 외부 트리거로 연결
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_OC3REF; // CNT=CCR3 (PWM 한주기의 정확히 중간지점일때 트리거링 됨.)
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;

  if (HAL_TIMEx_MasterConfigSynchronization(&htim2, &sMasterConfig) != HAL_OK)
  {
    return false;
  }

  sConfigOC.OCMode     = TIM_OCMODE_PWM1;
  sConfigOC.Pulse      = 0;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
  
  if (HAL_TIM_PWM_ConfigChannel(&htim2, &sConfigOC, TIM_CHANNEL_1) != HAL_OK)
  {
    return false;
  }

  if (HAL_TIM_PWM_ConfigChannel(&htim2, &sConfigOC, TIM_CHANNEL_2) != HAL_OK)
  {
    return false;
  }

  //   CH3: ADC 트리거 타이밍용 Output Compare (핀 출력 없음)
  //   OCMode  = TOGGLE : CNT=CCR3 도달 시 OC3REF 신호 발생
  //   Pulse   = ARR/2  = 249 → HIGH 구간 중간 시점
  // 매 주기마다 트리거
  sConfigOC.OCMode     = TIM_OCMODE_PWM2;  // CNT < CCR3 → LOW, CNT >= CCR3 → HIGH
  sConfigOC.Pulse      = 249;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;

  if (HAL_TIM_PWM_ConfigChannel(&htim2, &sConfigOC, TIM_CHANNEL_3) != HAL_OK)
  {
    return false;
  }

  HAL_TIM_MspPostInit(&htim2);

  if (HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_1) != HAL_OK)
  {
    return false;
  }

  if (HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_2) != HAL_OK)
  {
    return false;
  }

  // CH3 OC 시작, 이제 해당 채널의 pwm은 시간 측정용으로 사용되며, 적절한 시간에 adc 샘플링을 맞춰줄것임.
  if (HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_3) != HAL_OK)
    return false;

  return true;
}

void pwmWrite(uint8_t ch, uint16_t pwm_data)
{
  if (ch >= PWM_MAX_CH)
  {
    return;
  }

  if (pwm_data > pwm_tbl[ch].max_value)
  {
    return;
  }

  pwm_duty[ch] = pwm_data;

  // duty(0~MAX_PWM_VALUE)를 현재 ARR에 매핑
  uint32_t arr = htim2.Instance->ARR;
  uint32_t ccr = (uint32_t)pwm_duty[ch] * arr / pwm_tbl[ch].max_value;

  switch(ch)
  {
    case _DEF_PWM1:
      htim2.Instance->CCR1 = ccr;
      break;

    case _DEF_PWM2:
      htim2.Instance->CCR2 = ccr;
      break;
  }
}

uint16_t pwmRead(uint8_t ch)
{
  if (ch >= HW_PWM_MAX_CH) return 0;

  return pwm_duty[ch];
}

uint16_t pwmGetMax(uint8_t ch)
{
  if (ch >= HW_PWM_MAX_CH) return MAX_PWM_VALUE;

  return pwm_tbl[ch].max_value;
}


void HAL_TIM_Base_MspInit(TIM_HandleTypeDef *tim_base_handle)
{
  if (tim_base_handle->Instance == TIM2)
  {
    __HAL_RCC_TIM2_CLK_ENABLE();
  }
}

void HAL_TIM_MspPostInit(TIM_HandleTypeDef *tim_handle)
{
  if (tim_handle->Instance == TIM2)
  {
    MOTOR_PWM_GPIO_CLK_EN();

    GPIO_InitTypeDef gpio = {0};
    gpio.Pin       = MOTOR_PWM_A_PIN | MOTOR_PWM_B_PIN;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_NOPULL;
    gpio.Speed     = GPIO_SPEED_FREQ_LOW;
    gpio.Alternate = PWM_GPIO_AF;
    HAL_GPIO_Init(MOTOR_PWM_PORT, &gpio);
  }
}

void HAL_TIM_Base_MspDeInit(TIM_HandleTypeDef *tim_base_handle)
{
  if (tim_base_handle->Instance == TIM2)
  {
    __HAL_RCC_TIM2_CLK_DISABLE();
    HAL_GPIO_DeInit(MOTOR_PWM_PORT, MOTOR_PWM_A_PIN | MOTOR_PWM_B_PIN);
  }
}

/**
 * @brief 현재 APB1에 연결된 CLK GET
 */
static uint32_t pwmGetClk(void)
{
  RCC_ClkInitTypeDef clk_config;
  uint32_t flash_latency;

  HAL_RCC_GetClockConfig(&clk_config, &flash_latency);

  uint32_t pclk1 = HAL_RCC_GetPCLK1Freq();

  if (clk_config.APB1CLKDivider != RCC_HCLK_DIV1)
  {
    return pclk1 * 2;
  }
  else
  {
    return pclk1;
  }
}

#ifdef _USE_HW_PWM
void cliPwm(cli_args_t *args)
{
  bool ret = false;
  uint8_t  ch;
  uint32_t pwm;

  if (args->argc == 1 && args->isStr(0, "info"))
  {
    for (int i = 0; i < PWM_MAX_CH; i++)
    {
      cliPrintf("%02d. %-32s : %03d/%03d %-2d%%\n",
                i,
                pwm_tbl[i].p_name,
                pwm_duty[i],
                pwm_tbl[i].max_value,
                pwm_duty[i] * 100 / pwm_tbl[i].max_value);
    }
    ret = true;
  }
 // 주파수 출력, 바꿀수있게도
  if (args->argc == 3 && args->isStr(0, "set"))
  {
    ch  = (uint8_t)args->getData(1);
    pwm = (uint32_t)args->getData(2);

    ch = constrain(ch, 0, PWM_MAX_CH);

    pwmWrite(ch, pwm);
    cliPrintf("pwm ch%d %d\n", ch, pwm);
    ret = true;
  }

  if (args->argc == 2 && args->isStr(0, "get"))
  {
    ch = (uint8_t)args->getData(1);

    cliPrintf("pwm ch%d %d\n", ch, pwmRead(ch));
    ret = true;
  }

  if (ret == false)
  {
    cliPrintf("pwm info\n");
    cliPrintf("pwm set ch[0~1] pwm[0~999] \n", PWM_MAX_CH-1);
    cliPrintf("pwm get \n", PWM_MAX_CH-1);
  }

}
#endif

#endif
