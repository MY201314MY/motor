#include <stdlib.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/drivers/counter.h>
#include <zephyr/dt-bindings/pwm/stm32_pwm.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(operator, LOG_LEVEL_DBG);

#define PWM_DEV_NAME        DT_NODELABEL(pwm1)
#define PWM_PERIOD_NS       50000U    /* 20kHz PWM */
#define PWM_MIN_NS          1000U
#define PWM_MAX_NS          2000U

#define CH_U    1U
#define CH_V    2U
#define CH_W    3U

void timer_callback(const struct device *dev, void *user_data)
{
    LOG_INF("F:%s --- L:%d", __FILE__, __LINE__);
}

/* 
    HSI : 16 MHz
    div-m = < 0x4 >;
    mul-n = < 0x55 >;
    div-p = < 0x7 >;
    div-q = < 0x2 >;
    div-r = < 0x2 >;

    SYSCLK = 170 MHz
    APB1 = 170 MHz --> timer2 prescaler = 169 --> 1M Hz
*/

int bsp_motor_init(void)
{
    const struct device *pwm = DEVICE_DT_GET(DT_NODELABEL(pwm1));

    int ret = pwm_set(pwm, CH_U, PWM_PERIOD_NS, PWM_MIN_NS, PWM_POLARITY_NORMAL);
    if(ret<0)
    {
        LOG_ERR("ret : %d", ret);
    }
    ret = pwm_set(pwm, CH_U, PWM_PERIOD_NS, PWM_MIN_NS, PWM_STM32_COMPLEMENTARY);
    if(ret<0)
    {
        LOG_ERR("ret : %d", ret);
    }
    ret = pwm_set(pwm, CH_V, PWM_PERIOD_NS, PWM_MIN_NS, PWM_POLARITY_NORMAL);
    if(ret<0)
    {
        LOG_ERR("ret : %d", ret);
    }
    ret = pwm_set(pwm, CH_V, PWM_PERIOD_NS, PWM_MIN_NS, PWM_STM32_COMPLEMENTARY);
    if(ret<0)
    {
        LOG_ERR("ret : %d", ret);
    }
    ret = pwm_set(pwm, CH_W, PWM_PERIOD_NS, PWM_MIN_NS, PWM_POLARITY_NORMAL);
    if(ret<0)
    {
        LOG_ERR("ret : %d", ret);
    }
    ret = pwm_set(pwm, CH_W, PWM_PERIOD_NS, PWM_MIN_NS, PWM_STM32_COMPLEMENTARY);
    if(ret<0)
    {
        LOG_ERR("ret : %d", ret);
    }

    /* 1 second */
    const struct device *const counter = DEVICE_DT_GET(DT_NODELABEL(counter1));
    struct counter_top_cfg top_cfg = {
        .callback = timer_callback,
        .ticks = 49, /* 1 x 50 = 50 us --> 20 kHz */
        .user_data = NULL,
    };

    ret = counter_set_top_value(counter, &top_cfg);
    if (ret < 0) {
        LOG_ERR("Failed to set top value: %d", ret);
        return ret;
    }
    
    ret = counter_start(counter);
    if (ret < 0) {
        LOG_ERR("Failed to start counter: %d", ret);
        return ret;
    }

    return 0;
}

static int _operator(const struct shell *sh, size_t argc, char **argv)
{
    int operation = atoi(argv[1]);

    if (operation == 0)
    {
        
    }
    else if (operation == 1)
    {
		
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
