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

#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(operator, LOG_LEVEL_DBG);

#define Error_Handler()
#define PWM_PERIOD_CYCLES ((170000000/16000)&0xFFFF)

static uint32_t _brk = 0;
static uint32_t _up = 0;

TIM_HandleTypeDef htim1;

void HAL_TIM_PWM_MspInit(TIM_HandleTypeDef* htim_pwm)
{
  if(htim_pwm->Instance==TIM1)
  {
    /* USER CODE BEGIN TIM1_MspInit 0 */

    /* USER CODE END TIM1_MspInit 0 */
    /* Peripheral clock enable */
    __HAL_RCC_TIM1_CLK_ENABLE();
    /* USER CODE BEGIN TIM1_MspInit 1 */

    /* USER CODE END TIM1_MspInit 1 */

  }

}

void HAL_TIM_MspPostInit(TIM_HandleTypeDef* htim)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  if(htim->Instance==TIM1)
  {
    /* USER CODE BEGIN TIM1_MspPostInit 0 */

    /* USER CODE END TIM1_MspPostInit 0 */

    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    /**TIM1 GPIO Configuration
    PC13     ------> TIM1_CH1N
    PB15     ------> TIM1_CH3N
    PA8      ------> TIM1_CH1
    PA9      ------> TIM1_CH2
    PA10     ------> TIM1_CH3
    PA12     ------> TIM1_CH2N
    */
    GPIO_InitStruct.Pin = M1_PWM_UL_Pin;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_PULLDOWN;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF4_TIM1;
    HAL_GPIO_Init(M1_PWM_UL_GPIO_Port, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = M1_PWM_WL_Pin;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_PULLDOWN;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF4_TIM1;
    HAL_GPIO_Init(M1_PWM_WL_GPIO_Port, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = M1_PWM_UH_Pin|M1_PWM_VH_Pin|M1_PWM_WH_Pin|M1_PWM_VL_Pin;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_PULLDOWN;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF6_TIM1;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    /* USER CODE BEGIN TIM1_MspPostInit 1 */

    /* USER CODE END TIM1_MspPostInit 1 */
  }

}

/**
  * @brief TIM1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM1_Init(void)
{

  /* USER CODE BEGIN TIM1_Init 0 */

  /* USER CODE END TIM1_Init 0 */

  TIM_MasterConfigTypeDef MasterConfig = {0};
  TIMEx_BreakInputConfigTypeDef BreakInputConfig = {0};
  TIM_OC_InitTypeDef ConfigOC = {0};
  TIM_BreakDeadTimeConfigTypeDef BreakDeadTimeConfig = {0};

  /* USER CODE BEGIN TIM1_Init 1 */

  /* USER CODE END TIM1_Init 1 */
  htim1.Instance = TIM1;
  htim1.Init.Prescaler = 0;
  htim1.Init.CounterMode = TIM_COUNTERMODE_CENTERALIGNED1;
  htim1.Init.Period = ( PWM_PERIOD_CYCLES / 2);
  htim1.Init.ClockDivision = TIM_CLOCKDIVISION_DIV2;
  htim1.Init.RepetitionCounter = 1;
  htim1.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_PWM_Init(&htim1) != HAL_OK)
  {
    Error_Handler();
  }
  MasterConfig.MasterOutputTrigger = TIM_TRGO_OC4REF;
  MasterConfig.MasterOutputTrigger2 = TIM_TRGO2_RESET;
  MasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim1, &MasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  BreakInputConfig.Source = TIM_BREAKINPUTSOURCE_COMP1;
  BreakInputConfig.Enable = TIM_BREAKINPUTSOURCE_ENABLE;
  BreakInputConfig.Polarity = TIM_BREAKINPUTSOURCE_POLARITY_HIGH;
  if (HAL_TIMEx_ConfigBreakInput(&htim1, TIM_BREAKINPUT_BRK, &BreakInputConfig) != HAL_OK)
  {
    Error_Handler();
  }
  BreakInputConfig.Source = TIM_BREAKINPUTSOURCE_COMP2;
  if (HAL_TIMEx_ConfigBreakInput(&htim1, TIM_BREAKINPUT_BRK, &BreakInputConfig) != HAL_OK)
  {
    Error_Handler();
  }
  BreakInputConfig.Source = TIM_BREAKINPUTSOURCE_COMP4;
  if (HAL_TIMEx_ConfigBreakInput(&htim1, TIM_BREAKINPUT_BRK, &BreakInputConfig) != HAL_OK)
  {
    Error_Handler();
  }
  ConfigOC.OCMode = TIM_OCMODE_PWM1;
  ConfigOC.Pulse = ((PWM_PERIOD_CYCLES) / 4);
  ConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  ConfigOC.OCNPolarity = TIM_OCNPOLARITY_HIGH;
  ConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
  ConfigOC.OCIdleState = TIM_OCIDLESTATE_RESET;
  ConfigOC.OCNIdleState = TIM_OCNIDLESTATE_RESET;
  if (HAL_TIM_PWM_ConfigChannel(&htim1, &ConfigOC, TIM_CHANNEL_1) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_TIM_PWM_ConfigChannel(&htim1, &ConfigOC, TIM_CHANNEL_2) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_TIM_PWM_ConfigChannel(&htim1, &ConfigOC, TIM_CHANNEL_3) != HAL_OK)
  {
    Error_Handler();
  }
  ConfigOC.OCMode = TIM_OCMODE_PWM2;
  ConfigOC.Pulse = (((PWM_PERIOD_CYCLES) / 2) - (1));
  if (HAL_TIM_PWM_ConfigChannel(&htim1, &ConfigOC, TIM_CHANNEL_4) != HAL_OK)
  {
    Error_Handler();
  }
  BreakDeadTimeConfig.OffStateRunMode = TIM_OSSR_ENABLE;
  BreakDeadTimeConfig.OffStateIDLEMode = TIM_OSSI_ENABLE;
  BreakDeadTimeConfig.LockLevel = TIM_LOCKLEVEL_OFF;
  BreakDeadTimeConfig.DeadTime = ((uint16_t)((170 * 1) * 750 / 1000uL) / 2);
  BreakDeadTimeConfig.BreakState = TIM_BREAK_ENABLE;
  BreakDeadTimeConfig.BreakPolarity = TIM_BREAKPOLARITY_HIGH;
  BreakDeadTimeConfig.BreakFilter = 4;
  BreakDeadTimeConfig.BreakAFMode = TIM_BREAK_AFMODE_INPUT;
  BreakDeadTimeConfig.Break2State = TIM_BREAK2_DISABLE;
  BreakDeadTimeConfig.Break2Polarity = TIM_BREAK2POLARITY_HIGH;
  BreakDeadTimeConfig.Break2Filter = 3;
  BreakDeadTimeConfig.Break2AFMode = TIM_BREAK_AFMODE_INPUT;
  BreakDeadTimeConfig.AutomaticOutput = TIM_AUTOMATICOUTPUT_DISABLE;
  if (HAL_TIMEx_ConfigBreakDeadTime(&htim1, &BreakDeadTimeConfig) != HAL_OK)
  {
    Error_Handler();
  }
  
  /* USER CODE BEGIN TIM1_Init 2 */

  /* USER CODE END TIM1_Init 2 */
  HAL_TIM_MspPostInit(&htim1);

  __HAL_TIM_ENABLE_IT(&htim1, TIM_IT_UPDATE);
  __HAL_TIM_ENABLE_IT(&htim1, TIM_IT_BREAK);
  __HAL_TIM_ENABLE(&htim1);

}

void TIMx_BRK_M1_IRQHandler(void)
{
  _brk++;
  /* USER CODE BEGIN TIMx_BRK_M1_IRQn 0 */

  /* USER CODE END TIMx_BRK_M1_IRQn 0 */

  if (0U == LL_TIM_IsActiveFlag_BRK(TIM1))
  {
    /* Nothing to do */
  }
  else
  {
    LL_TIM_ClearFlag_BRK(TIM1);
  }

  if (0U == LL_TIM_IsActiveFlag_BRK2(TIM1))
  {
    /* Nothing to do */
  }
  else
  {
    LL_TIM_ClearFlag_BRK2(TIM1);
  }

  /* USER CODE BEGIN TIMx_BRK_M1_IRQn 1 */

  /* USER CODE END TIMx_BRK_M1_IRQn 1 */
}

/**
  * @brief  This function handles first motor TIMx Update interrupt request.
  * @param  None
  */
void TIMx_UP_M1_IRQHandler(void)
{
  _up++;
 /* USER CODE BEGIN TIMx_UP_M1_IRQn 0 */

 /* USER CODE END  TIMx_UP_M1_IRQn 0 */

  LL_TIM_ClearFlag_UPDATE(TIM1);

 /* USER CODE BEGIN TIMx_UP_M1_IRQn 1 */

 /* USER CODE END  TIMx_UP_M1_IRQn 1 */
}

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
        interrupt_init();
    }
    else if (operation == 1)
    {
      LOG_INF("up  : %d", DT_IRQ_BY_NAME(DT_NODELABEL(timers1), up, irq));
      LOG_INF("brk : %d", DT_IRQ_BY_NAME(DT_NODELABEL(timers1), brk, irq));

      LOG_INF("DIER = 0x%08X", TIM1->DIER);
      LOG_INF("CR1=%08X CNT=%u SR=%08X",
        TIM1->CR1,
        TIM1->CNT,
        TIM1->SR);
    }
    else if(operation == 2)
    {
        LOG_INF("up:%d -- brk:%d", _up, _brk);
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
