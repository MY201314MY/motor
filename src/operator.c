#include <stdlib.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/logging/log.h>

/* 引入 STM32 LL 库，确保高级定时器 TIM1 硬件主输出 (MOE) 被开启 */
#include <stm32_ll_tim.h>

LOG_MODULE_REGISTER(operator, LOG_LEVEL_DBG);

#define PWM_PERIOD_NS     50000U   // 20kHz 周期 (50微秒)
static uint32_t pwm_pulse_ns = 7500U; // 默认 15% 占空比，起步柔和且不发烫

/* ================== 纯 C 手动装填 6 通道硬件 PWM 配置 ================== */
static const struct pwm_dt_spec pwm_uh = { .dev = DEVICE_DT_GET(DT_NODELABEL(pwm1)), .channel = 1, .period = PWM_PERIOD_NS, .flags = PWM_POLARITY_NORMAL };
static const struct pwm_dt_spec pwm_vh = { .dev = DEVICE_DT_GET(DT_NODELABEL(pwm1)), .channel = 2, .period = PWM_PERIOD_NS, .flags = PWM_POLARITY_NORMAL };
static const struct pwm_dt_spec pwm_wh = { .dev = DEVICE_DT_GET(DT_NODELABEL(pwm1)), .channel = 3, .period = PWM_PERIOD_NS, .flags = PWM_POLARITY_NORMAL };

static const struct pwm_dt_spec pwm_ul = { .dev = DEVICE_DT_GET(DT_NODELABEL(pwm1)), .channel = 4, .period = PWM_PERIOD_NS, .flags = PWM_POLARITY_NORMAL };
static const struct pwm_dt_spec pwm_vl = { .dev = DEVICE_DT_GET(DT_NODELABEL(pwm1)), .channel = 5, .period = PWM_PERIOD_NS, .flags = PWM_POLARITY_NORMAL };
static const struct pwm_dt_spec pwm_wl = { .dev = DEVICE_DT_GET(DT_NODELABEL(pwm1)), .channel = 6, .period = PWM_PERIOD_NS, .flags = PWM_POLARITY_NORMAL };

// ========== 全局控制状态 ==========
static uint8_t comm_step = 0;
static bool motor_running = false;

#define ALIGNMENT_TIME_MS  500   // 转子预定位时间
#define START_INTERVAL_MS  80    // 起步换相间隔 (慢速，80ms切换一步)
#define TARGET_INTERVAL_MS 10    // 目标运行间隔 (你原先定的 10ms，速度较快)
#define RAMP_STEP_MS       2     // 每次换相提速的步长

static uint32_t current_interval = START_INTERVAL_MS;
static struct k_timer comm_timer;

// ========== 桥臂统一设置函数 (引入真正的 PWM 脉宽控制) ==========
static void set_bridge_level(bool uh, bool ul, bool vh, bool vl, bool wh, bool wl)
{
    pwm_set_pulse_dt(&pwm_uh, uh ? pwm_pulse_ns : 0);
    pwm_set_pulse_dt(&pwm_ul, ul ? pwm_pulse_ns : 0);
    pwm_set_pulse_dt(&pwm_vh, vh ? pwm_pulse_ns : 0);
    pwm_set_pulse_dt(&pwm_vl, vl ? pwm_pulse_ns : 0);
    pwm_set_pulse_dt(&pwm_wh, wh ? pwm_pulse_ns : 0);
    pwm_set_pulse_dt(&pwm_wl, wl ? pwm_pulse_ns : 0);
}

// ========== 标准 BLDC 六步换向真值表 ==========
static void set_commutation_step(uint8_t step)
{
    switch (step)
    {
        case 0: set_bridge_level(1,0, 0,0, 0,1); break; // U+ W-
        case 1: set_bridge_level(0,0, 1,0, 0,1); break; // V+ W-
        case 2: set_bridge_level(0,1, 1,0, 0,0); break; // V+ U-
        case 3: set_bridge_level(0,1, 0,0, 1,0); break; // W+ U-
        case 4: set_bridge_level(0,0, 0,1, 1,0); break; // W+ V-
        case 5: set_bridge_level(1,0, 0,1, 0,0); break; // U+ V-
        default: set_bridge_level(0,0, 0,0, 0,0); break; // 安全关闭
    }
}

// ========== 定时换向中断回调 (带平滑提速斜坡) ==========
static void comm_timer_cb(struct k_timer *timer_id)
{
    if (!motor_running) {
        set_commutation_step(99);
        return;
    }

    comm_step = (comm_step + 1) % 6;
    set_commutation_step(comm_step);

    // 换相斜坡：逐步减小换相间隔（平稳提速，防止直接起步卡死或剧烈抖动）
    if (current_interval > TARGET_INTERVAL_MS) {
        current_interval -= RAMP_STEP_MS;
        if (current_interval < TARGET_INTERVAL_MS) {
            current_interval = TARGET_INTERVAL_MS;
        }
        // 动态修改下一个节拍的定时器到期时间
        k_timer_start(&comm_timer, K_MSEC(current_interval), K_MSEC(current_interval));
    }
}

/* 提供给 main 初始化调用的入口 */
int bsp_motor_init(void)
{
    if (!device_is_ready(pwm_uh.dev)) {
        LOG_ERR("TIM1 PWM Controller driver not ready!");
        return -ENODEV;
    }

    /* 必须的一步：开启 TIM1 寄存器的主输出使能 (MOE) */
    TIM_TypeDef *tim1_base = (TIM_TypeDef *)0x40012C00;
    LL_TIM_EnableAllOutputs(tim1_base); 

    k_timer_init(&comm_timer, comm_timer_cb, NULL);
    return 0;
}

static int _operator(const struct shell *sh, size_t argc, char *argv[])
{
    int operation = atoi(argv[1]);

    if (operation == 0)
    {
        motor_running = false;
        k_timer_stop(&comm_timer);
        set_commutation_step(99); 
        shell_print(sh, "Motor stopped.");
    }
    else if (operation == 1)
    {
        // 动态调速后门：支持 operator num 1 [10-45] 修改占空比
        if (argc > 2) {
            uint32_t duty = atoi(argv[2]);
            if (duty >= 5 && duty <= 45) { // 限制最大 45% 占空比防烧
                pwm_pulse_ns = (PWM_PERIOD_NS * duty) / 100;
            }
        }

        motor_running = true;
        comm_step = 0;
        current_interval = START_INTERVAL_MS;

        shell_print(sh, "Locking rotor for alignment...");
        set_commutation_step(comm_step); // Step 0 静止定位拉正转子

        // 500ms 后定位结束，进入斜坡强刷
        k_timer_start(&comm_timer, K_MSEC(ALIGNMENT_TIME_MS), K_MSEC(current_interval));
        shell_print(sh, "Smooth ramp-up started. Target interval: %d ms", TARGET_INTERVAL_MS);
    }
    else
    {
        shell_print(sh, "Usage: operator num 1 [duty_percent] / operator num 0");
    }

    return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(operator_commands,
    SHELL_CMD(num, NULL, "Control motor status", _operator),
    SHELL_SUBCMD_SET_END
);
SHELL_CMD_REGISTER(operator, &operator_commands, "example for operator", NULL);