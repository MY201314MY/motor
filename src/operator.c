#include <stdlib.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>

#include <stm32g4xx_hal.h>
#include <stm32_ll_rcc.h>
#include <stm32_ll_tim.h>

#include "pin.h"
#include "bsp_adc.h"
#include "bsp_dac.h"
#include "opamp.h"
#include "timer.h"

#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(operator, LOG_LEVEL_DBG);

static void interrupt_init()
{
  IRQ_CONNECT(
    DT_IRQ_BY_NAME(DT_NODELABEL(timers1), up, irq),
    DT_IRQ_BY_NAME(DT_NODELABEL(timers1), up, priority),
    TIMx_UP_M1_IRQHandler,
    NULL, 0);

  irq_enable(DT_IRQ_BY_NAME(DT_NODELABEL(timers1), up, irq));

  IRQ_CONNECT(
    DT_IRQ_BY_NAME(DT_NODELABEL(timers1), brk, irq),
    DT_IRQ_BY_NAME(DT_NODELABEL(timers1), brk, priority),
    TIMx_BRK_M1_IRQHandler,
    NULL, 0);

  irq_enable(DT_IRQ_BY_NAME(DT_NODELABEL(timers1), brk, irq));
}

static int _operator(const struct shell *sh, size_t argc, char **argv)
{
    int operation = atoi(argv[1]);

    if (operation == 0)
    {
        MX_TIM1_Init();
        MX_ADC1_Init();
        MX_ADC2_Init();
        MX_DAC3_Init();
        MX_OPAMP1_Init();
        MX_OPAMP2_Init();
        MX_OPAMP3_Init();
        
        interrupt_init();
    }
    else if (operation == 1)
    {
      LOG_INF("up  irq : %d", DT_IRQ_BY_NAME(DT_NODELABEL(timers1), up, irq));
      LOG_INF("brk irq : %d", DT_IRQ_BY_NAME(DT_NODELABEL(timers1), brk, irq));

      LOG_INF("DIER = 0x%08X", TIM1->DIER);
      LOG_INF("CR1=%08X CNT=%u SR=%08X",
        TIM1->CR1,
        TIM1->CNT,
        TIM1->SR);
    }
    else if(operation == 2)
    {
        
    }
	else if(operation == 3)
	{
		
	}
    else
    {
        
    }
    return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(operator_commands,
    SHELL_CMD(num, NULL, "BLDC operation", _operator),
    SHELL_SUBCMD_SET_END
);
SHELL_CMD_REGISTER(operator, &operator_commands, "BLDC", NULL);
