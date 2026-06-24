#include <stdlib.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/drivers/entropy.h>

#include <zephyr/drivers/gpio.h>

#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(operator, LOG_LEVEL_DBG);

#define GPIO_CH1_P_PORT DT_NODELABEL(gpioa)
#define GPIO_CH1_P_PIN  8

#define GPIO_CH2_P_PORT DT_NODELABEL(gpioa)
#define GPIO_CH2_P_PIN  9

#define GPIO_CH3_P_PORT DT_NODELABEL(gpioa)
#define GPIO_CH3_P_PIN  10

#define GPIO_CH1_N_PORT DT_NODELABEL(gpioc)
#define GPIO_CH1_N_PIN  13

#define GPIO_CH2_N_PORT DT_NODELABEL(gpioa)
#define GPIO_CH2_N_PIN  12

#define GPIO_CH3_N_PORT DT_NODELABEL(gpiob)
#define GPIO_CH3_N_PIN  15

// ========== 全局状态 ==========
// 六步换向序号 0~5
static uint8_t comm_step = 0;
// 电机启停标志
static bool motor_running = false;
// 换向周期：单位ms，数值越大转速越慢，建议 5~20ms
#define STEP_INTERVAL_MS 10
// 初始对齐时间
#define ALIGNMENT_TIME_MS 500
// 定时对象
static struct k_timer comm_timer;

// ========== 桥臂统一设置函数 ==========
// uh:U上桥, ul:U下桥, vh:V上桥, vl:V下桥, wh:W上桥, wl:W下桥
static void set_bridge_level(bool uh, bool ul, bool vh, bool vl, bool wh, bool wl)
{
    gpio_pin_set(DEVICE_DT_GET(GPIO_CH1_P_PORT), GPIO_CH1_P_PIN, uh);
    gpio_pin_set(DEVICE_DT_GET(GPIO_CH1_N_PORT), GPIO_CH1_N_PIN, ul);

    gpio_pin_set(DEVICE_DT_GET(GPIO_CH2_P_PORT), GPIO_CH2_P_PIN, vh);
    gpio_pin_set(DEVICE_DT_GET(GPIO_CH2_N_PORT), GPIO_CH2_N_PIN, vl);

    gpio_pin_set(DEVICE_DT_GET(GPIO_CH3_P_PORT), GPIO_CH3_P_PIN, wh);
    gpio_pin_set(DEVICE_DT_GET(GPIO_CH3_N_PORT), GPIO_CH3_N_PIN, wl);
}

// ========== 六步换向真值表（BLDC标准导通逻辑） ==========
// Step0: U+ W-
// Step1: V+ W-
// Step2: V+ U-
// Step3: W+ U-
// Step4: W+ V-
// Step5: U+ V-
static void set_commutation_step(uint8_t step)
{
    switch (step)
    {
        case 0: set_bridge_level(1,0, 0,0, 0,1); break;
        case 1: set_bridge_level(0,0, 1,0, 0,1); break;
        case 2: set_bridge_level(0,1, 1,0, 0,0); break;
        case 3: set_bridge_level(0,1, 0,0, 1,0); break;
        case 4: set_bridge_level(0,0, 0,1, 1,0); break;
        case 5: set_bridge_level(1,0, 0,1, 0,0); break;
        default: set_bridge_level(0,0, 0,0, 0,0); break; // 全部关断
    }
}

// ========== 定时换向中断回调 ==========
static void comm_timer_cb(struct k_timer *timer_id)
{
    if (!motor_running)
    {
        set_commutation_step(99);
        return;
    }
    // 步进循环 0~5
    comm_step = (comm_step + 1) % 6;
    set_commutation_step(comm_step);
}

int bsp_gpio_init(void)
{
    gpio_pin_configure(DEVICE_DT_GET(GPIO_CH1_P_PORT), GPIO_CH1_P_PIN, GPIO_OUTPUT_LOW);
    gpio_pin_configure(DEVICE_DT_GET(GPIO_CH2_P_PORT), GPIO_CH2_P_PIN, GPIO_OUTPUT_LOW);
    gpio_pin_configure(DEVICE_DT_GET(GPIO_CH3_P_PORT), GPIO_CH3_P_PIN, GPIO_OUTPUT_LOW);

    gpio_pin_configure(DEVICE_DT_GET(GPIO_CH1_N_PORT), GPIO_CH1_N_PIN, GPIO_OUTPUT_LOW);
    gpio_pin_configure(DEVICE_DT_GET(GPIO_CH2_N_PORT), GPIO_CH2_N_PIN, GPIO_OUTPUT_LOW);
    gpio_pin_configure(DEVICE_DT_GET(GPIO_CH3_N_PORT), GPIO_CH3_N_PIN, GPIO_OUTPUT_LOW);

    k_timer_init(&comm_timer, comm_timer_cb, NULL);

    return 0;
}

static int _operator(const struct shell *sh, size_t argc, char *argv[])
{
    int operation = atoi(argv[1]);
    LOG_DBG("operation %d selected", operation);

    if (operation == 0)
    {
        motor_running = false;
        k_timer_stop(&comm_timer);
        set_commutation_step(99); // 全部桥臂关闭
        shell_print(sh, "Motor Stop");
    }
    else if (operation == 1)
    {
        motor_running = true;
        comm_step = 0;
        set_commutation_step(comm_step);
        shell_print(sh, "Motor Aligning...");
        k_timer_start(&comm_timer, K_MSEC(ALIGNMENT_TIME_MS), K_MSEC(STEP_INTERVAL_MS));
        shell_print(sh, "Motor Start, Step interval: %d ms", STEP_INTERVAL_MS);
    }
    else
    {
        LOG_WRN("unknown operation");
        shell_print(sh, "Usage: operator num 1(start) / operator num 0(stop)");
    }

    return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(operator_commands,
	SHELL_CMD(num, NULL,
		"operator",
		_operator),
	SHELL_SUBCMD_SET_END
);

SHELL_CMD_REGISTER(operator, &operator_commands,
		   "example for operator", NULL);

