#include <stdlib.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/dt-bindings/pwm/stm32_pwm.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(operator, LOG_LEVEL_DBG);

#define PWM_DEV_NAME        DT_NODELABEL(pwm1)
#define PWM_PERIOD_NS       100000U
static uint32_t pwm_pulse_ns = 15000U;

#define CH_U    1U
#define CH_V    2U
#define CH_W    3U

static uint8_t comm_step = 0;
static bool motor_running = false;

#define ALIGNMENT_TIME_MS   500
#define START_INTERVAL_MS   80
#define TARGET_INTERVAL_MS  10
#define RAMP_STEP_MS        2
static uint32_t current_interval = START_INTERVAL_MS;
static struct k_timer comm_timer;

static void set_phase(const struct device *dev, uint32_t ch, bool en_pos, bool en_neg)
{
    if (en_pos && en_neg) {
        LOG_ERR("Shoot-through protection triggered on ch%u", ch);
        pwm_set(dev, ch, PWM_PERIOD_NS, 0, PWM_POLARITY_NORMAL);
        pwm_set(dev, ch, PWM_PERIOD_NS, 0, STM32_PWM_COMPLEMENTARY);
        return;
    }
    pwm_set(dev, ch, PWM_PERIOD_NS, en_pos ? pwm_pulse_ns : 0, PWM_POLARITY_NORMAL);
    pwm_set(dev, ch, PWM_PERIOD_NS, en_neg ? pwm_pulse_ns : 0, STM32_PWM_COMPLEMENTARY);
}

static void set_bridge_level(bool uh, bool ul, bool vh, bool vl, bool wh, bool wl)
{
    const struct device *dev = DEVICE_DT_GET(PWM_DEV_NAME);
    set_phase(dev, CH_U, uh, ul);
    set_phase(dev, CH_V, vh, vl);
    set_phase(dev, CH_W, wh, wl);
}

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
        default: set_bridge_level(0,0, 0,0, 0,0); break;
    }
}

static void comm_timer_cb(struct k_timer *timer_id)
{
    if (!motor_running)
    {
        set_commutation_step(99);
        return;
    }

    comm_step = (comm_step + 1) % 6;
    set_commutation_step(comm_step);

    if (current_interval > TARGET_INTERVAL_MS)
    {
        current_interval -= RAMP_STEP_MS;
        if (current_interval < TARGET_INTERVAL_MS)
            current_interval = TARGET_INTERVAL_MS;

        k_timer_start(&comm_timer, K_MSEC(current_interval), K_MSEC(current_interval));
    }
}

int bsp_motor_init(void)
{
    pwm_pulse_ns = PWM_PERIOD_NS*0.15;
    const struct device *dev = DEVICE_DT_GET(PWM_DEV_NAME);
    if (!device_is_ready(dev))
    {
        LOG_ERR("PWM device pwm1 not ready");
        return -ENODEV;
    }

    set_commutation_step(99);
    k_timer_init(&comm_timer, comm_timer_cb, NULL);
    LOG_INF("Motor PWM init ok");
    return 0;
}

static int _operator(const struct shell *sh, size_t argc, char **argv)
{
    int operation = atoi(argv[1]);

    if (operation == 0)
    {
        motor_running = false;
        k_timer_stop(&comm_timer);
        set_commutation_step(99);
        shell_print(sh, "Motor STOPPED");
    }
    else if (operation == 1)
    {
        uint32_t duty = atoi(argv[2]);
        if (duty >= 1 && duty <= 90)
        {
            pwm_pulse_ns = (PWM_PERIOD_NS * duty) / 100U;
            shell_print(sh, "Set duty %u%%", duty);
        }

        if (motor_running)
        {
            shell_print(sh, "Motor already running");
            return 0;
        }

        motor_running = true;
        comm_step = 0;
        current_interval = START_INTERVAL_MS;

        shell_print(sh, "Start rotor alignment %d ms", ALIGNMENT_TIME_MS);
        set_commutation_step(comm_step);
        k_msleep(ALIGNMENT_TIME_MS);

        k_timer_start(&comm_timer, K_MSEC(current_interval), K_MSEC(current_interval));
        shell_print(sh, "Run ramp-up, target interval %d ms", TARGET_INTERVAL_MS);
    }
    else
    {
        shell_print(sh, "Usage: operator num 1 [duty%%] | operator num 0");
    }
    return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(operator_commands,
    SHELL_CMD(num, NULL, "Motor start/stop control", _operator),
    SHELL_SUBCMD_SET_END
);
SHELL_CMD_REGISTER(operator, &operator_commands, "BLDC 6-step PWM(pwm_set only)", NULL);
