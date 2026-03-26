#include "ap.h"

static void canMsgProcess(can_msg_t *msg);
static void apButtonProcess(void);
static void apLoopCallback(void);

/* TODO:
 * - 이 값은 반드시 "SPI Flash 주소"여야 한다.
 * - 지금 MOTOR_CAL_SLAVE_ADDR 이름은 혼동이 크므로, 가능하면 ap_def.h에서
 *   MOTOR_CAL_FLASH_ADDR 같은 이름으로 바꾸는 걸 권장.
 */
#ifndef MOTOR_CAL_FLASH_ADDR
#define MOTOR_CAL_FLASH_ADDR MOTOR_CAL_SLAVE_ADDR
#endif

// 버튼 이벤트
static button_event_t btn_event;

static bool req_mcu_reset = false;

void apInit(void)
{
  cliOpen(HW_UART_CH_DEBUG, 115200);
  canOpen(MOTOR_CAN_CH, MOTOR_CAN_MODE, MOTOR_CAN_FRAME, MOTOR_CAN_BAUD, MOTOR_CAN_BAUD_DATA);
  buttonEventInit(&btn_event, 5);

  linearMtInit();

  // 기존에 등록된 모터 calibration값을 불러와 적용한다.
  linearMtLoadAdc(MOTOR_CH_0, MOTOR_CAL_FLASH_ADDR);

  // motor show 등의 cli loop에 갇혔을때 디버깅을 위한 이중호출
  cliSetLoopCallback(apLoopCallback);
}

void apMain(void)
{
  while (1)
  {
    cliMain();
    canUpdate();

    while (canMsgAvailable(MOTOR_CAN_CH))
    {
      can_msg_t msg;
      canMsgRead(MOTOR_CAN_CH, &msg);
      canMsgProcess(&msg);
    }

    apButtonProcess();
    linearMtUpdate();

    // 현재 정보를 "MOTOR_STATE_CAN_INTERVEL" 마다 보낸다.
    static uint32_t pre_time;
    static uint8_t  tx_cnt;

    // mcu 리셋 요청이 들어오면 리셋한다.
    if (req_mcu_reset)
    {
      req_mcu_reset = false;

      // flash write/erase 마무리 시간 + CAN 송신 버퍼 처리 여유
      delay(50);

      resetToReset();
    }

    if (millis() - pre_time > MOTOR_STATE_CAN_INTERVEL)
    {
      pre_time = millis();

      uint8_t limitPressed = 0;

      if (buttonGetPressed(1))
        limitPressed |= 0x01;
      if (buttonGetPressed(2))
        limitPressed |= 0x02;

      can_msg_t tx_msg;

      tx_msg.frame   = CAN_CLASSIC;
      tx_msg.id_type = CAN_STD;
      tx_msg.dlc     = CAN_DLC_7;
      tx_msg.id      = MOTOR_CAN_ID_SEND_STATE;
      tx_msg.length  = 7;
      tx_msg.data[0] = tx_cnt++;
      tx_msg.data[1] = (uint8_t)linearMtGetState(MOTOR_CH_0);
      tx_msg.data[2] = linearMtGetAngle(MOTOR_CH_0);
      tx_msg.data[3] = linearMtGetSpeed(MOTOR_CH_0);

      // adc값도 포함 (raw: 0~4095 가정)
      int32_t  rawAdc32 = linearMtGetRaw(MOTOR_CH_0);
      uint16_t rawAdc16 = (uint16_t)rawAdc32;

      tx_msg.data[4] = (uint8_t)(rawAdc16 >> 8);
      tx_msg.data[5] = (uint8_t)(rawAdc16 & 0xFF);

      // 리미트 스위치 pressed 여부
      tx_msg.data[6] = limitPressed;

      canMsgWrite(MOTOR_CAN_CH, &tx_msg, 10);
    }
  }
}

static void canMsgProcess(can_msg_t *msg)
{
  switch (msg->id)
  {
    case MOTOR_CAN_ID_SET_BASIC:
      if (msg->length >= 5)
      {
        uint8_t  target_angle = msg->data[0];
        uint8_t  speed_min    = msg->data[1];
        uint8_t  speed_max    = msg->data[2];
        uint8_t  soft_on      = msg->data[3];
        uint32_t soft_time    = (uint32_t)msg->data[4] * 10;

        uint8_t  applied_speed = soft_on ? speed_max : speed_min;
        uint32_t applied_soft  = soft_on ? soft_time : 0;

        logPrintf("[CAN] SET_BASIC : angle=%d, speed=%d, soft=%s, soft_time=%lums\n",
                  target_angle,
                  applied_speed,
                  soft_on ? "ON" : "OFF",
                  (unsigned long)applied_soft);

        linearMtSetSpeed(MOTOR_CH_0, applied_speed);
        linearMtSetSoftTime(MOTOR_CH_0, applied_soft);
        linearMtSetAngle(MOTOR_CH_0, target_angle);
      }
      else
      {
        logPrintf("[CAN] SET_BASIC : invalid length=%u (need>=5)\n", (unsigned)msg->length);
      }
      break;

    case MOTOR_CAN_ID_SET_STOP:
      logPrintf("[CAN] SET_STOP  : immediate stop\n");
      linearMtStop(MOTOR_CH_0);
      break;

    case MOTOR_CAN_ID_CAL_MIN:
      {
        if (msg->length >= 1)
        {
          uint8_t use_current = msg->data[0];
          int32_t adc_value;

          if (use_current)
          {
            adc_value = linearMtGetRaw(MOTOR_CH_0);
            logPrintf("[CAN] CAL_MIN   : use_current=1, adc=%ld\n", (long)adc_value);

            linearMtSetAdcMin(MOTOR_CH_0, adc_value);
            linearMtSaveAdc(MOTOR_CH_0, MOTOR_CAL_FLASH_ADDR);
          }
          else if (msg->length >= 3)
          {
            adc_value = (int32_t)(((uint16_t)msg->data[1] << 8) | msg->data[2]);
            logPrintf("[CAN] CAL_MIN   : use_current=0, adc=%ld\n", (long)adc_value);

            linearMtSetAdcMin(MOTOR_CH_0, adc_value);
            linearMtSaveAdc(MOTOR_CH_0, MOTOR_CAL_FLASH_ADDR);
          }
          else
          {
            logPrintf("[CAN] CAL_MIN   : use_current=0 but length=%u (need>=3)\n", (unsigned)msg->length);
          }
        }
        else
        {
          logPrintf("[CAN] CAL_MIN   : invalid length=%u (need>=1)\n", (unsigned)msg->length);
        }
        break;
      }

    case MOTOR_CAN_ID_CAL_MAX:
      {
        if (msg->length >= 1)
        {
          uint8_t use_current = msg->data[0];
          int32_t adc_value;

          if (use_current)
          {
            adc_value = linearMtGetRaw(MOTOR_CH_0);
            logPrintf("[CAN] CAL_MAX   : use_current=1, adc=%ld\n", (long)adc_value);

            linearMtSetAdcMax(MOTOR_CH_0, adc_value);
            linearMtSaveAdc(MOTOR_CH_0, MOTOR_CAL_FLASH_ADDR);
          }
          else if (msg->length >= 3)
          {
            adc_value = (int32_t)(((uint16_t)msg->data[1] << 8) | msg->data[2]);
            logPrintf("[CAN] CAL_MAX   : use_current=0, adc=%ld\n", (long)adc_value);

            linearMtSetAdcMax(MOTOR_CH_0, adc_value);
            linearMtSaveAdc(MOTOR_CH_0, MOTOR_CAL_FLASH_ADDR);
          }
          else
          {
            logPrintf("[CAN] CAL_MAX   : use_current=0 but length=%u (need>=3)\n", (unsigned)msg->length);
          }
        }
        else
        {
          logPrintf("[CAN] CAL_MAX   : invalid length=%u (need>=1)\n", (unsigned)msg->length);
        }
        break;
      }

    case MOTOR_CAN_ID_SET_DIRECT:
      {
        if (msg->length >= 2)
        {
          uint8_t direction = msg->data[0];
          uint8_t speed     = msg->data[1];

          const char *dir_str = "STOP";
          if (direction == 1) dir_str = "FWD";
          if (direction == 2) dir_str = "REV";

          logPrintf("[CAN] DIRECT    : dir=%s(%d), speed=%d\n",
                    dir_str, direction, speed);

          linearMtSetDirect(MOTOR_CH_0, direction, speed);
        }
        else
        {
          logPrintf("[CAN] DIRECT    : invalid length=%u (need>=2)\n", (unsigned)msg->length);
        }
        break;
      }

    case MOTOR_CAN_ID_SET_RAW_TARGET:
      {
        if (msg->length >= 2)
        {
          int32_t targetRaw = ((uint16_t)msg->data[0] << 8) | msg->data[1];
          logPrintf("[CAN] RAW_TARGET: raw=%ld\n", (long)targetRaw);

          linearMtSetRawTarget(MOTOR_CH_0, targetRaw);
        }
        else
        {
          logPrintf("[CAN] RAW_TARGET: invalid length=%u (need>=2)\n", (unsigned)msg->length);
        }
        break;
      }

    case MOTOR_CAN_ID_SET_TIMEOUT:
      {
        if (msg->length >= 1)
        {
          uint8_t  timeout_sec_u8 = msg->data[0];
          uint16_t timeout_sec    = (uint16_t)timeout_sec_u8;

          if (timeout_sec_u8 == 0)
          {
            logPrintf("[CAN] SET_TIMEOUT: ignored (timeout=0)\n");
            break;
          }

          linearMtSetMoveTimeoutSec(MOTOR_CH_0, timeout_sec);

          bool saved = linearMtSaveAdc(MOTOR_CH_0, MOTOR_CAL_SLAVE_ADDR);

          logPrintf("[CAN] SET_TIMEOUT: %u sec, saved=%d\n",
                    (unsigned)timeout_sec_u8, (int)saved);
        }
        else
        {
          logPrintf("[CAN] SET_TIMEOUT: invalid length=%u (need>=1)\n", (unsigned)msg->length);
        }
        break;
      }

    case MOTOR_CAN_ID_FACTORY_RESET:
      {
        logPrintf("[CAN] FACTORY_RESET rx (id=0x%03X, len=%u)\n",
                  (unsigned)msg->id, (unsigned)msg->length);

        linearMtFactoryReset(MOTOR_CH_0);
        logPrintf("[CAN] FACTORY_RESET applied to RAM\n");

        bool ok = linearMtSaveAdc(MOTOR_CH_0, MOTOR_CAL_SLAVE_ADDR);
        logPrintf("[CAN] FACTORY_RESET save flash addr=0x%08X, ok=%d\n",
                  (unsigned)MOTOR_CAL_SLAVE_ADDR, (int)ok);

        if (ok)
        {
          req_mcu_reset = true;
          logPrintf("[CAN] FACTORY_RESET -> MCU reset scheduled\n");
        }
        else
        {
          logPrintf("[CAN] FACTORY_RESET -> save failed, no reset\n");
        }
        break;
      }

    case MOTOR_CAN_ID_SAVE_CONFIG:
      {
        bool ok = linearMtSaveAdc(MOTOR_CH_0, MOTOR_CAL_SLAVE_ADDR);
        logPrintf("[CAN] SAVE_CONFIG: saved=%d\n", (int)ok);
        break;
      }

    default:
      logPrintf("[CAN] UNKNOWN   : id=0x%03X, length=%u\n",
                (unsigned)msg->id, (unsigned)msg->length);
      break;
  }
}

// 버튼 처리
static void apButtonProcess(void)
{
  if (buttonEventGetPressed(&btn_event, 1))
  {
    linearMtStop(MOTOR_CH_0);

    int32_t adc_value = linearMtGetRaw(MOTOR_CH_0);
    linearMtSetAdcMin(MOTOR_CH_0, adc_value);
    linearMtSaveAdc(MOTOR_CH_0, MOTOR_CAL_FLASH_ADDR);
  }

  if (buttonEventGetPressed(&btn_event, 2))
  {
    linearMtStop(MOTOR_CH_0);

    int32_t adc_value = linearMtGetRaw(MOTOR_CH_0);
    linearMtSetAdcMax(MOTOR_CH_0, adc_value);
    linearMtSaveAdc(MOTOR_CH_0, MOTOR_CAL_FLASH_ADDR);
  }
}

// cli 콜백
static void apLoopCallback(void)
{
  canUpdate();
  linearMtUpdate();

  while (canMsgAvailable(MOTOR_CAN_CH))
  {
    can_msg_t msg;
    canMsgRead(MOTOR_CAN_CH, &msg);
    canMsgProcess(&msg);
  }

  apButtonProcess();
}
