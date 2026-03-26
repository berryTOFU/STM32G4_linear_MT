#include "common/hw/include/adc.h"

#ifdef _USE_HW_ADC
#include "cli.h"
#include "cli_gui.h"

typedef struct
{
  ADC_HandleTypeDef *p_hadc;
  uint32_t           channel;
  uint32_t           rank;
  const char        *p_name;
} adc_tbl_t;

#ifdef _USE_HW_CLI
static void cliAdc(cli_args_t *args);
#endif

static bool is_init = false;

ADC_HandleTypeDef hadc1;
DMA_HandleTypeDef hdma_adc1;

volatile static uint16_t __attribute__((aligned(4))) adc_data[ADC_MAX_CH];

static const adc_tbl_t adc_tbl[ADC_MAX_CH] =
{
  {&hadc1, MOTOR_ADC_CHANNEL, ADC_REGULAR_RANK_1, "MOTOR_ADC"},
};

bool adcInit(void)
{
  bool                   ret     = true;
  ADC_ChannelConfTypeDef sConfig = {0};

  // ADC1 설정
  hadc1.Instance                                = ADC1;
  hadc1.Init.ClockPrescaler                     = ADC_CLOCK_SYNC_PCLK_DIV4;
  hadc1.Init.Resolution                         = ADC_RESOLUTION_12B;
  hadc1.Init.DataAlign                          = ADC_DATAALIGN_RIGHT;
  hadc1.Init.GainCompensation                   = 0;
  hadc1.Init.ScanConvMode                       = ADC_SCAN_ENABLE;
  hadc1.Init.EOCSelection                       = ADC_EOC_SINGLE_CONV;
  hadc1.Init.LowPowerAutoWait                   = DISABLE;
  hadc1.Init.ContinuousConvMode                 = DISABLE; // PWM의 트리거가 작동한 시점에서만 샘플링 해야하기때문에 DISABLE
  hadc1.Init.NbrOfConversion                    = 1;
  hadc1.Init.DiscontinuousConvMode              = DISABLE;

  // TIM의 TRGO 신호가 오면 ADC 변환을 한다. (해당 경우는 TIM2에서의 트리거를 받는다.)
  hadc1.Init.ExternalTrigConv                   = ADC_EXTERNALTRIG_T2_TRGO;
  // TRGO의 어떤 엣지에서 변환을 시작할지 결정. 해당 경우에는 RISING.
  hadc1.Init.ExternalTrigConvEdge               = ADC_EXTERNALTRIGCONVEDGE_RISING;

  hadc1.Init.DMAContinuousRequests              = ENABLE;
  hadc1.Init.Overrun                            = ADC_OVR_DATA_PRESERVED;
  hadc1.Init.OversamplingMode                   = ENABLE;
  hadc1.Init.Oversampling.Ratio                 = ADC_OVERSAMPLING_RATIO_8;
  hadc1.Init.Oversampling.RightBitShift         = ADC_RIGHTBITSHIFT_3;
  hadc1.Init.Oversampling.TriggeredMode         = ADC_TRIGGEREDMODE_SINGLE_TRIGGER;
  hadc1.Init.Oversampling.OversamplingStopReset = ADC_REGOVERSAMPLING_CONTINUED_MODE;

  HAL_ADC_DeInit(&hadc1);

  if (HAL_ADC_Init(&hadc1) != HAL_OK)
  {
    ret = false;
  }

  // ADC 캘리브레이션
  if (ret == true)
  {
    if (HAL_ADCEx_Calibration_Start(&hadc1, ADC_SINGLE_ENDED) != HAL_OK)
    {
      ret = false;
    }
  }

  // 채널 설정
  if (ret == true)
  {
    sConfig.Channel      = ADC_CHANNEL_4;
    sConfig.Rank         = ADC_REGULAR_RANK_1;
    sConfig.SamplingTime = ADC_SAMPLETIME_47CYCLES_5; // 필터로 노이즈를 잡을 예정이므로, 짧게
    sConfig.SingleDiff   = ADC_SINGLE_ENDED;
    sConfig.OffsetNumber = ADC_OFFSET_NONE;
    sConfig.Offset       = 0;

    for (int i = 0; i < ADC_MAX_CH; i++)
    {
      sConfig.Channel = adc_tbl[i].channel;
      sConfig.Rank    = adc_tbl[i].rank;
      if (HAL_ADC_ConfigChannel(adc_tbl[i].p_hadc, &sConfig) != HAL_OK)
      {
        ret = false;
        break;
      }
    }
  }

  // DMA 연속 변환 START
  if (ret == true)
  {
    if (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_data, ADC_MAX_CH) != HAL_OK)
    {
      ret = false;
    }
  }

  is_init = ret;

  cliPrintf("[%s] adcInit()\n", is_init ? "OK" : "NG");

#ifdef _USE_HW_CLI
  cliAdd("adc", cliAdc);
#endif

  return ret;
}

bool adcIsInit(void)
{
  return is_init;
}

int32_t adcRead(uint8_t ch)
{
  if (!is_init || ch >= ADC_MAX_CH)
  {
    return 0;
  }
  return adc_data[ch];
}

int32_t adcRead8(uint8_t ch)
{
  return adcRead(ch) >> 4;
}

int32_t adcRead10(uint8_t ch)
{
  return adcRead(ch) >> 2;
}

int32_t adcRead12(uint8_t ch)
{
  return adcRead(ch);
}

int32_t adcRead16(uint8_t ch)
{
  return adcRead(ch) << 4;
}

uint8_t adcGetRes(uint8_t ch)
{
  if (MOTOR_ADC_RESOLUTION == ADC_RESOLUTION_12B)
  {
    return 12;
  }

  return 0;
}

float adcReadVoltage(uint8_t ch)
{
  return adcConvVoltage(ch, adcRead(ch));
}

float adcConvVoltage(uint8_t ch, uint32_t adc_value)
{
  float ret = 0;

  switch (ch)
  {
    default:
      ret = ((float)adc_value * 3.3f) / 4095.f;
      break;
  }

  return ret;
}

bool adcReset(void)
{
  bool                   ret     = true;
  ADC_ChannelConfTypeDef sConfig = {0};

  HAL_ADC_Stop(&hadc1);
  HAL_ADC_Stop_DMA(&hadc1);

  hadc1.Instance                   = ADC1;
  hadc1.Init.ClockPrescaler        = ADC_CLOCK_SYNC_PCLK_DIV4;
  hadc1.Init.Resolution            = ADC_RESOLUTION_12B;
  hadc1.Init.DataAlign             = ADC_DATAALIGN_RIGHT;
  hadc1.Init.GainCompensation      = 0;
  hadc1.Init.ScanConvMode          = (ADC_MAX_CH > 1) ? ADC_SCAN_ENABLE : ADC_SCAN_DISABLE;
  hadc1.Init.EOCSelection          = ADC_EOC_SINGLE_CONV;
  hadc1.Init.LowPowerAutoWait      = DISABLE;
  hadc1.Init.ContinuousConvMode    = DISABLE; // PWM의 트리거가 작동한 시점에서만 샘플링 해야하기때문에 DISABLE
  hadc1.Init.NbrOfConversion       = 1;
  hadc1.Init.DiscontinuousConvMode = DISABLE;

  // TIM의 TRGO 신호가 오면 ADC 변환을 한다. (해당 경우는 TIM2에서의 트리거를 받는다.)
  hadc1.Init.ExternalTrigConv      = ADC_EXTERNALTRIG_T2_TRGO;
  // TRGO의 어떤 엣지에서 변환을 시작할지 결정. 해당 경우에는 RISING.
  hadc1.Init.ExternalTrigConvEdge  = ADC_EXTERNALTRIGCONVEDGE_RISING;
  
  hadc1.Init.DMAContinuousRequests = ENABLE;
  hadc1.Init.Overrun               = ADC_OVR_DATA_PRESERVED;
  hadc1.Init.OversamplingMode      = ENABLE;

  if (HAL_ADC_DeInit(&hadc1) != HAL_OK)
  {
    ret = false;
  }
  if (HAL_ADC_Init(&hadc1) != HAL_OK)
  {
    ret = false;
  }
  if (HAL_ADCEx_Calibration_Start(&hadc1, ADC_SINGLE_ENDED) != HAL_OK)
  {
    ret = false;
  }

  sConfig.SamplingTime = ADC_SAMPLETIME_47CYCLES_5;
  sConfig.SingleDiff   = ADC_SINGLE_ENDED;
  sConfig.OffsetNumber = ADC_OFFSET_NONE;
  sConfig.Offset       = 0;

  for (int i = 0; i < ADC_MAX_CH; i++)
  {
    sConfig.Channel = adc_tbl[i].channel;
    sConfig.Rank    = adc_tbl[i].rank;
    if (HAL_ADC_ConfigChannel(adc_tbl[i].p_hadc, &sConfig) != HAL_OK)
    {
      ret = false;
      break;
    }
  }

  if (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_data, ADC_MAX_CH) != HAL_OK)
  {
    ret = false;
  }

  return ret;
}

void HAL_ADC_MspInit(ADC_HandleTypeDef *adcHandle)
{
  GPIO_InitTypeDef         GPIO_InitStruct = {0};
  RCC_PeriphCLKInitTypeDef PeriphClkInit   = {0};
  if (adcHandle->Instance == ADC1)
  {
    /* USER CODE BEGIN ADC1_MspInit 0 */

    /* USER CODE END ADC1_MspInit 0 */

    /** Initializes the peripherals clocks
     */
    PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_ADC12;
    PeriphClkInit.Adc12ClockSelection  = RCC_ADC12CLKSOURCE_SYSCLK;
    if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
    {
      Error_Handler();
    }

    /* ADC1 clock enable */
    __HAL_RCC_ADC12_CLK_ENABLE();

    __HAL_RCC_GPIOA_CLK_ENABLE();
    /**ADC1 GPIO Configuration
    PA3     ------> ADC1_IN4
    */
    GPIO_InitStruct.Pin  = GPIO_PIN_3;
    GPIO_InitStruct.Mode = GPIO_MODE_ANALOG;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    /* ADC1 DMA Init */
    /* ADC1 Init */
    hdma_adc1.Instance                 = DMA1_Channel1;
    hdma_adc1.Init.Request             = DMA_REQUEST_ADC1;
    hdma_adc1.Init.Direction           = DMA_PERIPH_TO_MEMORY;
    hdma_adc1.Init.PeriphInc           = DMA_PINC_DISABLE;
    hdma_adc1.Init.MemInc              = DMA_MINC_ENABLE;
    hdma_adc1.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
    hdma_adc1.Init.MemDataAlignment    = DMA_MDATAALIGN_HALFWORD;
    hdma_adc1.Init.Mode                = DMA_CIRCULAR;
    hdma_adc1.Init.Priority            = DMA_PRIORITY_LOW;
    if (HAL_DMA_Init(&hdma_adc1) != HAL_OK)
    {
      Error_Handler();
    }

    __HAL_LINKDMA(adcHandle, DMA_Handle, hdma_adc1);

    /* USER CODE BEGIN ADC1_MspInit 1 */

    /* USER CODE END ADC1_MspInit 1 */
  }
}

void HAL_ADC_MspDeInit(ADC_HandleTypeDef *adcHandle)
{
  if (adcHandle->Instance == ADC1)
  {
    /* USER CODE BEGIN ADC1_MspDeInit 0 */

    /* USER CODE END ADC1_MspDeInit 0 */
    /* Peripheral clock disable */
    __HAL_RCC_ADC12_CLK_DISABLE();

    /**ADC1 GPIO Configuration
    PA3     ------> ADC1_IN4
    */
    HAL_GPIO_DeInit(GPIOA, GPIO_PIN_3);

    /* ADC1 DMA DeInit */
    HAL_DMA_DeInit(adcHandle->DMA_Handle);
    /* USER CODE BEGIN ADC1_MspDeInit 1 */

    /* USER CODE END ADC1_MspDeInit 1 */
  }
}


#ifdef _USE_HW_CLI
void cliAdc(cli_args_t *args)
{
  bool ret = false;

  if (args->argc == 1 && args->isStr(0, "info"))
  {
    cliPrintf("adc init : %d\n", is_init);
    cliPrintf("adc res  : %d\n", adcGetRes(0));

    for (int i = 0; i < ADC_MAX_CH; i++)
    {
      cliPrintf("%02d. %-32s : %04d\n", i, adc_tbl[i].p_name, adcRead(i));
    }
    ret = true;
  }

  if (args->argc == 1 && args->isStr(0, "show"))
  {
    cliGui()->showCursor(false);
    while (cliKeepLoop())
    {
      for (int i = 0; i < ADC_MAX_CH; i++)
      {
        cliPrintf("%02d. %-32s : %04d \n", i, adc_tbl[i].p_name, adcRead(i));
      }
      delay(50);
      cliPrintf("\x1B[%dA", ADC_MAX_CH);
    }
    cliPrintf("\x1B[%dB", ADC_MAX_CH);
    cliGui()->showCursor(true);
    ret = true;
  }

  if (args->argc == 2 && args->isStr(0, "show") && args->isStr(1, "vol"))
  {
    cliGui()->showCursor(false);
    while (cliKeepLoop())
    {
      for (int i = 0; i < ADC_MAX_CH; i++)
      {
        float vol = adcReadVoltage(i);
        cliPrintf("%02d. %-32s : %d.%02dV \n",
                  i,
                  adc_tbl[i].p_name,
                  (int)vol,
                  (int)(vol * 100) % 100);
      }
      delay(50);
      cliPrintf("\x1B[%dA", ADC_MAX_CH);
    }
    cliPrintf("\x1B[%dB", ADC_MAX_CH);
    cliGui()->showCursor(true);
    ret = true;
  }

  if (args->argc == 1 && args->isStr(0, "reset"))
  {
    cliPrintf("adc reset : %s\n", adcReset() ? "OK" : "NG");
    ret = true;
  }

  if (ret != true)
  {
    cliPrintf("adc info\n");
    cliPrintf("adc show\n");
    cliPrintf("adc show vol\n");
    cliPrintf("adc reset\n");
  }
}
#endif
#endif
