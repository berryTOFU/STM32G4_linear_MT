#include "hw.h"

bool ret = false;

bool hwInit(void)
{
//  bspInit();
  
  #ifdef _USE_HW_CLI
  cliInit();
  #endif

  uartInit();
  for (int i=0; i<HW_UART_MAX_CH; i++)
  {
    uartOpen(i, 115200);
  }

  logInit();

  logOpen(HW_LOG_CH, 115200);
  logPrintf("\r\n[ Solarai Firmware Begin... ]\r\n");
  
  gpioInit();

  swtimerInit();
  buttonInit();
  
  rtcInit();
  resetInit();
  
  pwmInit();
  
  spiInit();
  spiFlashInit();
  
  canInit();

  adcInit();
  return true;
}


