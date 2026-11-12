"""Regression: retired panel pins cannot enter the touchscreen control path."""
from pathlib import Path
import re

ROOT=Path(__file__).resolve().parents[2]
def read(name):return (ROOT/name).read_text(encoding='utf-8')
def require(ok,message):
    if not ok:raise AssertionError(message)

ioc=dict(line.split('=',1) for line in read('arm_6_axes_0.ioc').splitlines() if '=' in line)
retired=('PA6','PA7','PB10','PB11','PC4','PE9','PE10','PE11')
for pin in retired:
    require(not any(key.startswith(pin+'.') for key in ioc),'Old panel pin configured: '+pin)
require('I2C2' not in ioc.values() and 'TIM3' not in ioc.values(),'Retired peripheral in IOC')
require('NVIC.EXTI15_10_IRQn' not in ioc,'Retired stop IRQ enabled')
require(ioc['NVIC.TimeBaseIP']=='TIM1','HAL tick was accidentally removed')
for retired_file in ('Core/Src/i2c.c','Core/Src/tim.c','Core/Inc/i2c.h','Core/Inc/tim.h',
                     'UI/input_local.c','UI/input_local.h','UI/Backends/ssd1306.c','UI/ui_raster.c'):
    require(not (ROOT/retired_file).exists(),'Retired file remains: '+retired_file)
service=read('App/service_tasks.c');control=read('App/app_tasks.c');main=read('Core/Src/main.c')
for source in (service,control):
    for forbidden in ('HAL_GPIO_ReadPin(', 'Encoder_GetHandle(', 'InputLocal_', 'BOARD_SOFT_STOP_PIN'):
        require(forbidden not in source,'Old hardware event source remains: '+forbidden)
for forbidden in ('MX_I2C2_Init','MX_TIM3_Init','"i2c.h"','"tim.h"'):
    require(forbidden not in main,'Retired initialization remains: '+forbidden)
require('UiEvent event = UI_EVENT_NONE;' in service,'Event must start inert')
require('HmiDgus_TakeEvent(' in service and 'App_RequestSoftStop();' in service,'Touch/stop path removed')
require('LocalUi_Handle(' in service and 'CommandManager_Submit(&cmd)' in service,'Business UI dispatch removed')
require('soft_stop_latched = true;' in control and 'CommandManager_Clear();' in control,'Stop latch/queue clear removed')
require('if (soft_stop)' in control and 'OperationManager_SoftStop(&operation, &robot, now);' in control,'Control soft stop removed')
require('if (!soft_stop && CommandManager_Take(&business))' in control,'Stop must precede business commands')
require('if (pin == BOARD_HX_DOUT_PIN)' in service,'HX711 callback accidentally removed')
require('EXTI15_10_IRQHandler' not in read('Core/Src/stm32f4xx_it.c'),'Retired strong IRQ remains')
require('HAL_NVIC_EnableIRQ(EXTI9_5_IRQn)' in read('Core/Src/gpio.c'),'HX711 IRQ removed')
require(not re.search(r'^#define\s+HAL_I2C_MODULE_ENABLED\b',read('Core/Inc/stm32f4xx_hal_conf.h'),re.M),'Unused I2C module still enabled')
for source in (read('CMakeLists.txt'),read('.eide/eide.yml')):
    require('UI/Backends/ssd1306.c' not in source and 'Core/Src/i2c.c' not in source and 'Core/Src/tim.c' not in source,'Old build dependency remains')
for active in ('MX_CAN1_Init();','MX_SDIO_SD_Init();','MX_USART2_UART_Init();'):
    require(active in main,'Required peripheral removed: '+active)
print('Touch-only IOC / no legacy input polling or initialization / HMI dispatch / stop priority / retained CAN, TF, HX711, UART, HAL tick PASS')
