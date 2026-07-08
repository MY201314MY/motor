#include <stdlib.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>

#include <stm32_ll_rcc.h>
#include <stm32_ll_tim.h>
#include <stm32g4xx_hal.h>

#include "bsp_adc.h"
#include "bsp_dac.h"
#include "opamp.h"
#include "pin.h"
#include "timer.h"
#include "rcm.h"

#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(operator, LOG_LEVEL_DBG);

static void peripherals_interrupt_init() {
    IRQ_CONNECT(DT_IRQ_BY_NAME(DT_NODELABEL(timers1), up, irq),
                DT_IRQ_BY_NAME(DT_NODELABEL(timers1), up, priority),
                TIMx_UP_M1_IRQHandler, NULL, 0);
    irq_enable(DT_IRQ_BY_NAME(DT_NODELABEL(timers1), up, irq));

    IRQ_CONNECT(DT_IRQ_BY_NAME(DT_NODELABEL(timers1), brk, irq),
                DT_IRQ_BY_NAME(DT_NODELABEL(timers1), brk, priority),
                TIMx_BRK_M1_IRQHandler, NULL, 0);
    irq_enable(DT_IRQ_BY_NAME(DT_NODELABEL(timers1), brk, irq));

    IRQ_CONNECT(DT_IRQ_BY_IDX(DT_NODELABEL(adc1), 0, irq),
                DT_IRQ_BY_IDX(DT_NODELABEL(adc1), 0, priority),
                ADC1_2_IRQHandler, NULL, 0);
    irq_enable(DT_IRQ_BY_IDX(DT_NODELABEL(adc1), 0, irq));
}

static int _operator(const struct shell *sh, size_t argc, char **argv) {
    int operation = atoi(argv[1]);

    if (operation == 0) {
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

        peripherals_interrupt_init();

        if (LL_ADC_IsEnabled(ADC1) == 0)
        {
            LL_ADC_DisableIT_EOC(ADC1);
            LL_ADC_ClearFlag_EOC(ADC1);
            LL_ADC_DisableIT_JEOC(ADC1);
            LL_ADC_ClearFlag_JEOC(ADC1);

            LL_ADC_StartCalibration(ADC1, LL_ADC_SINGLE_ENDED);
            while (1U == LL_ADC_IsCalibrationOnGoing(ADC1)) {
                ;
            }

            while (0U == LL_ADC_IsActiveFlag_ADRDY(ADC1)) {
                LL_ADC_Enable(ADC1);
            }
        } else {
        }

        if (LL_ADC_IsEnabled(ADC2) == 0)
        {
            LL_ADC_DisableIT_EOC(ADC2);
            LL_ADC_ClearFlag_EOC(ADC2);
            LL_ADC_DisableIT_JEOC(ADC2);
            LL_ADC_ClearFlag_JEOC(ADC2);

            LL_ADC_StartCalibration(ADC2, LL_ADC_SINGLE_ENDED);
            while (1U == LL_ADC_IsCalibrationOnGoing(ADC2)) {
                ;
            }

            while (0U == LL_ADC_IsActiveFlag_ADRDY(ADC2)) {
                LL_ADC_Enable(ADC2);
            }
        } else {
        }

        {
            {
                extern TIM_HandleTypeDef htim1;
                LL_TIM_SetTriggerOutput(TIM1, LL_TIM_TRGO_OC4REF);
                HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_4);
                __HAL_TIM_ENABLE_IT(&htim1, TIM_IT_UPDATE);
            }

            extern ADC_HandleTypeDef hadc1;
            LL_ADC_ClearFlag_JEOS(ADC1);
            LL_ADC_EnableIT_JEOS(ADC1);
            HAL_ADCEx_InjectedStart_IT(&hadc1);

            extern ADC_HandleTypeDef hadc2;
            LL_ADC_ClearFlag_JEOS(ADC2);
            LL_ADC_EnableIT_JEOS(ADC2);
            HAL_ADCEx_InjectedStart_IT(&hadc2);
        }

        {
            rcm_convert_t vbus_conf = {
                .ADC = ADC1,
                .channel = 1,
                .time = LL_ADC_SAMPLINGTIME_47CYCLES_5,
                .data = 0,
                .id = 0
            };
            rcm_register_convert(&vbus_conf);

            rcm_convert_t ntc_conf = {
                .ADC = ADC1,
                .channel = 5,
                .time = LL_ADC_SAMPLINGTIME_47CYCLES_5,
                .data = 0,
                .id = 1
            };
            rcm_register_convert(&ntc_conf);

            rcm_convert_t resistor_conf = {
                .ADC = ADC1,
                .channel = 11,
                .time = LL_ADC_SAMPLINGTIME_47CYCLES_5,
                .data = 0,
                .id = 2
            };
            rcm_register_convert(&resistor_conf);

            rcm_exec_next_convert();
        }

        LOG_INF("start up");
    } else if (operation == 1) {
        LOG_INF("up  irq : %d", DT_IRQ_BY_NAME(DT_NODELABEL(timers1), up, irq));
        LOG_INF("brk irq : %d",
                DT_IRQ_BY_NAME(DT_NODELABEL(timers1), brk, irq));
        LOG_INF("ADC irq : %d", DT_IRQ_BY_IDX(DT_NODELABEL(adc1), 0, irq));

        LOG_INF("DIER = 0x%08X", TIM1->DIER);
        LOG_INF("CR1=%08X CNT=%u SR=%08X", TIM1->CR1, TIM1->CNT, TIM1->SR);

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

        LOG_INF("TIM1->CCR1=%d", TIM1->CCR1);
        LOG_INF("TIM1->CCR2=%d", TIM1->CCR2);
        LOG_INF("TIM1->CCR3=%d", TIM1->CCR3);

        LOG_INF("TIM1->PSC=%d", TIM1->PSC);
        LOG_INF("TIM1->ARR=%d", TIM1->ARR);

        LOG_INF("ADC1->JDR1=%d", ADC1->JDR1);
        LOG_INF("ADC1->JDR2=%d", ADC1->JDR2);
    }
    else if (operation == 2)
    {
        float vbus = adc_read_vbus_voltage();
        float temp = adc_read_ntc_temperature();
        float speed = adc_read_resistor_speed();
        LOG_INF("VBUS = %.2f V, NTC Temp = %.2f C, Resistor Speed = %.2f %%", (double)vbus, (double)temp, (double)speed);
    } else if (operation == 3) {
        uint16_t u = LL_ADC_INJ_ReadConversionData12(ADC1, LL_ADC_INJ_RANK_1);
        uint16_t v = LL_ADC_INJ_ReadConversionData12(ADC1, LL_ADC_INJ_RANK_2);
        uint16_t w = LL_ADC_INJ_ReadConversionData12(ADC2, LL_ADC_INJ_RANK_1);

        LOG_INF("U=%u, V=%u, W=%u", u, v, w);
    }
    else
    {
    }
    return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(operator_commands,
                               SHELL_CMD(num, NULL, "BLDC operation",
                                         _operator),
                               SHELL_SUBCMD_SET_END);
SHELL_CMD_REGISTER(operator, &operator_commands, "BLDC", NULL);
