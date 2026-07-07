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

  IRQ_CONNECT(
    DT_IRQ_BY_IDX(DT_NODELABEL(adc1), 0, irq),
    DT_IRQ_BY_IDX(DT_NODELABEL(adc1), 0, priority),
    ADC1_2_IRQHandler,
    NULL,
    0);

  irq_enable(DT_IRQ_BY_IDX(DT_NODELABEL(adc1), 0, irq));
}

static int _operator(const struct shell *sh, size_t argc, char **argv)
{
    int operation = atoi(argv[1]);

    if (operation == 0)
    {
        __HAL_RCC_GPIOC_CLK_ENABLE();
        __HAL_RCC_GPIOF_CLK_ENABLE();
        __HAL_RCC_GPIOA_CLK_ENABLE();
        __HAL_RCC_GPIOB_CLK_ENABLE();

        MX_TIM1_Init();
        MX_ADC1_Init();
        MX_ADC2_Init();
        MX_DAC3_Init();
        MX_OPAMP1_Init();
        MX_OPAMP2_Init();
        MX_OPAMP3_Init();

        interrupt_init();

        /* Motor 1 ADC interrupt */
        LL_ADC_ClearFlag_JEOS(ADC1);
        LL_ADC_EnableIT_JEOS(ADC1);
        /* Motor 1 timer slave mode ITR1 (TIMER2) sensitive */
        LL_TIM_SetTriggerInput(TIM1, LL_TIM_TS_ITR1);
        LL_TIM_SetSlaveMode(TIM1, LL_TIM_SLAVEMODE_TRIGGER);



    }
    else if (operation == 1)
    {
      LOG_INF("up  irq : %d", DT_IRQ_BY_NAME(DT_NODELABEL(timers1), up, irq));
      LOG_INF("brk irq : %d", DT_IRQ_BY_NAME(DT_NODELABEL(timers1), brk, irq));
      LOG_INF("ADC irq : %d", DT_IRQ_BY_IDX(DT_NODELABEL(adc1), 0, irq));

      LOG_INF("DIER = 0x%08X", TIM1->DIER);
      LOG_INF("CR1=%08X CNT=%u SR=%08X",
        TIM1->CR1,
        TIM1->CNT,
        TIM1->SR);

    LOG_INF("ADC1->ISR = 0x%08X", ADC1->ISR);
    LOG_INF("ADC1->CR = 0x%08X", ADC1->CR);
    LOG_INF("ADC1->CFGR = 0x%08X", ADC1->CFGR);
    LOG_INF("ADC1->JSQR = 0x%08X", ADC1->JSQR);
    LOG_INF("TIM1->CR2 = 0x%08X", TIM1->CR2);
    LOG_INF("TIM1->CCR4 = 0x%08X", TIM1->CCR4);

    LOG_INF("TIM1->CCMR2 = %08X", TIM1->CCMR2);
    LOG_INF("TIM1->CCER  = %08X", TIM1->CCER);
    LOG_INF("TIM1->BDTR  = %08X", TIM1->BDTR);
    LOG_INF("TIM1->EGR   = %08X", TIM1->EGR);

    LOG_INF("ADC1->IER   = %08X", ADC1->IER);
    LOG_INF("ADC1->SMPR1 = %08X", ADC1->SMPR1);
    LOG_INF("ADC1->SQR1  = %08X", ADC1->SQR1);

    LOG_INF("TIM1->CCR1=%d",TIM1->CCR1);
    LOG_INF("TIM1->CCR2=%d",TIM1->CCR2);
    LOG_INF("TIM1->CCR3=%d",TIM1->CCR3);

    LOG_INF("TIM1->PSC=%d",TIM1->PSC);
    LOG_INF("TIM1->ARR=%d",TIM1->ARR);

    LOG_INF("ADC1->JDR1=%d",ADC1->JDR1);
    LOG_INF("ADC1->JDR2=%d",ADC1->JDR2);
    }
    else if(operation == 2)
    {
        TIM1->EGR |= TIM_EGR_CC4G;
        TIM1->CCER |= TIM_CCER_CC4E;
    }
    else if(operation == 3)
    {
      extern ADC_HandleTypeDef hadc1;
      extern ADC_HandleTypeDef hadc2;

      LL_ADC_ClearFlag_JEOS(ADC1);
      LL_ADC_EnableIT_JEOS(ADC1);

      HAL_ADC_Start(&hadc1);
      HAL_ADCEx_InjectedStart_IT(&hadc1);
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
