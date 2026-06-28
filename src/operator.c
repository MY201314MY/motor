#include <stdlib.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/dt-bindings/pwm/stm32_pwm.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(operator, LOG_LEVEL_DBG);

/* ========== 硬件宏配置 ========== */
#define PWM_DEV_NAME        DT_NODELABEL(pwm1)
#define PWM_PERIOD_NS       100000U    /* 10kHz PWM */
#define PWM_MIN_NS          1000U
#define PWM_MAX_NS          90000U

#define GPIO_BEMF_PORT      DT_NODELABEL(gpiob)
#define GPIO_BEMF_PIN       5

#define CH_U    1U
#define CH_V    2U
#define CH_W    3U

/* 启动开环参数 */
#define ALIGNMENT_TIME_MS   350
#define START_INTERVAL_MS   35
#define TARGET_INTERVAL_MS  18
#define RAMP_STEP_MS        1
static uint32_t current_interval = START_INTERVAL_MS;
static struct k_timer comm_timer;

/* 闭环切换阈值：累计有效过零点数量 */
#define ZCD_SWITCH_CNT      12
/* 过零相位补偿基础延时，可根据电机微调 */
#define ZCD_BASE_DELAY_US   1200
/* 过零防抖阈值(mV)，抑制毛刺误触发 */
#define ZCD_HYSTERESIS_MV   80

/* PI 转速环参数 放大100倍定点运算，完全消除全局浮点 */
#define KP_SPEED            8
#define KI_SPEED            2
#define SPEED_SCALE         100
#define SPEED_SAMPLE_PERIOD_MS 100
#define RPM_MAX             8000
#define RPM_MIN             500
static int16_t set_rpm = 2000;    /* 目标转速默认2000rpm 整型 */
static int16_t act_rpm = 0;
static int32_t speed_integral = 0;

/* 全局状态定义 */
enum motor_state {
	MOTOR_STATE_STOP,
	MOTOR_STATE_ALIGN,
	MOTOR_STATE_OPEN_LOOP,
	MOTOR_STATE_CLOSED_LOOP
};
static enum motor_state motor_state = MOTOR_STATE_STOP;

static uint8_t comm_step = 0;
static bool motor_running = false;
static uint32_t pwm_pulse_ns = 15000U;

#define ADC_CH_NUM 3
static int32_t bemf_volt[ADC_CH_NUM];
static int32_t mid_voltage = 1650;
static uint32_t zcd_counter = 0;

/* 转速计时变量 */
static uint64_t last_comm_time = 0;
static uint32_t total_comm_steps = 0;

#if !DT_NODE_EXISTS(DT_PATH(zephyr_user)) || \
	!DT_NODE_HAS_PROP(DT_PATH(zephyr_user), io_channels)
#error "No suitable devicetree overlay specified"
#endif

#define DT_SPEC_AND_COMMA_FOR_INPUTS(node_id, prop, idx) \
	COND_CODE_1(DT_PHA_HAS_CELL_AT_IDX(node_id, prop, idx, input), \
		    (ADC_DT_SPEC_GET_BY_IDX(node_id, idx),), ())

static const struct adc_dt_spec adc_channels[] = {
	DT_FOREACH_PROP_ELEM(DT_PATH(zephyr_user), io_channels,
			     DT_SPEC_AND_COMMA_FOR_INPUTS)
};

/* ========== PWM 桥臂驱动函数 ========== */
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
    comm_step = step;
    uint64_t now = k_uptime_get_32();
    if (motor_state == MOTOR_STATE_CLOSED_LOOP) {
        if (last_comm_time != 0) {
            uint64_t delta_ms = now - last_comm_time;
            if (delta_ms > 10) {
                total_comm_steps++;
            }
        }
        last_comm_time = now;
    }

    switch (step)
    {
        case 0: set_bridge_level(1,0, 0,0, 0,1); break; // U+ W- 悬空V
        case 1: set_bridge_level(0,0, 1,0, 0,1); break; // V+ W- 悬空U
        case 2: set_bridge_level(0,1, 1,0, 0,0); break; // V+ U- 悬空W
        case 3: set_bridge_level(0,1, 0,0, 1,0); break; // W+ U- 悬空V
        case 4: set_bridge_level(0,0, 0,1, 1,0); break; // W+ V- 悬空U
        case 5: set_bridge_level(1,0, 0,1, 0,0); break; // U+ V- 悬空W
        default: set_bridge_level(0,0, 0,0, 0,0); break;
    }
}

/* 获取当前步悬空相 0=U 1=V 2=W */
static uint8_t get_floating_phase(void)
{
	switch(comm_step)
	{
		case 0: return 1;
		case 1: return 0;
		case 2: return 2;
		case 3: return 1;
		case 4: return 0;
		case 5: return 2;
		default: return 0;
	}
}

/* ========== ADC 采集 + 动态中点校准 ========== */
static int adc_sample_all(void)
{
	int err;
	uint16_t buf;
	struct adc_sequence sequence = {
		.buffer = &buf,
		.buffer_size = sizeof(buf),
	};

	for (size_t i = 0U; i < ARRAY_SIZE(adc_channels); i++) {
		int32_t val_mv;
		adc_sequence_init_dt(&adc_channels[i], &sequence);
		err = adc_read_dt(&adc_channels[i], &sequence);
		if (err < 0) {
			LOG_ERR("ch%u read err:%d",i,err);
			return err;
		}
		val_mv = (int32_t)buf;
		adc_raw_to_millivolts_dt(&adc_channels[i], &val_mv);
		bemf_volt[i] = val_mv;
	}
	return 0;
}

/* 开机校准真实中点电压 */
static void calibrate_mid_voltage(void)
{
	int64_t sum = 0;
	adc_sample_all();
	sum += bemf_volt[0] + bemf_volt[1] + bemf_volt[2];
	k_msleep(10);
	adc_sample_all();
	sum += bemf_volt[0] + bemf_volt[1] + bemf_volt[2];
	k_msleep(10);
	adc_sample_all();
	sum += bemf_volt[0] + bemf_volt[1] + bemf_volt[2];
	mid_voltage = sum / 9;
	LOG_INF("Auto calibrated mid voltage: %d mV", mid_voltage);
}

/* 带滞环防抖过零检测 */
static bool check_zcd(void)
{
	static int32_t prev_volt = 0;
	uint8_t float_ch = get_floating_phase();
	int32_t curr = bemf_volt[float_ch];
	bool cross = false;
	int32_t upper_th = mid_voltage + ZCD_HYSTERESIS_MV;
	int32_t lower_th = mid_voltage - ZCD_HYSTERESIS_MV;

	/* 下降沿过零 */
	if ((prev_volt > upper_th) && (curr < lower_th)) {
		cross = true;
	}
	/* 上升沿过零 */
	else if ((prev_volt < lower_th) && (curr > upper_th)) {
		cross = true;
	}
	prev_volt = curr;
	return cross;
}

/* ========== 定点整型PI调节器（无浮点） ========== */
static void speed_pi_calc(void)
{
	int32_t error = (int32_t)set_rpm - (int32_t)act_rpm;
	int32_t out = (KP_SPEED * error)/SPEED_SCALE + speed_integral / SPEED_SCALE;
	speed_integral += KI_SPEED * error;

	/* 积分限幅防饱和 */
	if (speed_integral > 250000) speed_integral = 250000;
	if (speed_integral < -250000) speed_integral = -250000;

	/* 输出限幅映射PWM占空比 */
	if (out > 90) out = 90;
	if (out < 5) out = 5;

	pwm_pulse_ns = (uint32_t)((uint64_t)PWM_PERIOD_NS * out / 100U);
	if (pwm_pulse_ns < PWM_MIN_NS) pwm_pulse_ns = PWM_MIN_NS;
	if (pwm_pulse_ns > PWM_MAX_NS) pwm_pulse_ns = PWM_MAX_NS;
}

/* 计算实际转速 rpm 整型 */
static void calc_rpm(void)
{
	if (total_comm_steps < 6) return;
	uint64_t now = k_uptime_get_32();
	static uint64_t last_calc_tick = 0;
	if ((now - last_calc_tick) < SPEED_SAMPLE_PERIOD_MS) return;

	/* 6步一圈 整数运算 */
	uint32_t delta_ms = now - last_calc_tick;
	uint64_t rpm_val = ((uint64_t)total_comm_steps * 60000UL) / (6UL * delta_ms);
	act_rpm = (int16_t)rpm_val;

	total_comm_steps = 0;
	last_calc_tick = now;
	speed_pi_calc();
}

/* ========== 开环换向定时器回调 ========== */
static void comm_timer_cb(struct k_timer *timer_id)
{
    if (!motor_running || motor_state != MOTOR_STATE_OPEN_LOOP)
        return;

    set_commutation_step((comm_step + 1) % 6);

    if (current_interval > TARGET_INTERVAL_MS)
    {
        current_interval -= RAMP_STEP_MS;
        if (current_interval < TARGET_INTERVAL_MS)
            current_interval = TARGET_INTERVAL_MS;
        k_timer_start(&comm_timer, K_MSEC(current_interval), K_MSEC(current_interval));
    }
}

/* ========== 核心ADC后台线程：ADC采样 + 过零判断 + 闭环换向 + 转速计算 ========== */
static void adc_loop_thread(void *p1, void *p2, void *p3)
{
	while(1)
	{
		k_usleep(350); /* 350us高速采样，兼顾响应与CPU负载 */
		if(!motor_running)
			continue;

		adc_sample_all();
		calc_rpm();

		switch(motor_state)
		{
		case MOTOR_STATE_ALIGN:
			break;

		case MOTOR_STATE_OPEN_LOOP:
			if(check_zcd())
			{
				zcd_counter++;
				if(zcd_counter >= ZCD_SWITCH_CNT)
				{
					motor_state = MOTOR_STATE_CLOSED_LOOP;
					zcd_counter = 0;
					k_timer_stop(&comm_timer);
					last_comm_time = 0;
					total_comm_steps = 0;
					speed_integral = 0;
					LOG_INF("==== Switch to BEMF Closed-Loop + PI Speed Regulate ====");
				}
			}
			break;

		case MOTOR_STATE_CLOSED_LOOP:
			if(check_zcd())
			{
				/* 相位补偿延时换向 */
				k_usleep(ZCD_BASE_DELAY_US);
				set_commutation_step((comm_step + 1) % 6);
			}
			break;

		default: break;
		}
	}
}
K_THREAD_STACK_DEFINE(adc_stack, 1024);
struct k_thread adc_tcb;

/* ========== 初始化 ========== */
int bsp_motor_init(void)
{
    int ret = 0;
	ret = gpio_pin_configure(DEVICE_DT_GET(GPIO_BEMF_PORT), GPIO_BEMF_PIN, GPIO_OUTPUT_HIGH);
	if(ret<0)
	{
	    LOG_ERR("gpio_pin_configure failed with ret:%d", ret);
        return ret;
	}

    pwm_pulse_ns = (PWM_PERIOD_NS * 15)/100U;
    const struct device *dev = DEVICE_DT_GET(PWM_DEV_NAME);
    if (!device_is_ready(dev))
    {
        LOG_ERR("PWM device pwm1 not ready");
        return -ENODEV;
    }

    set_commutation_step(99);
    k_timer_init(&comm_timer, comm_timer_cb, NULL);
    
    for (size_t i = 0U; i < ARRAY_SIZE(adc_channels); i++) {
		if (!adc_is_ready_dt(&adc_channels[i])) {
			LOG_ERR("ADC controller device %s not ready\n", adc_channels[i].dev->name);
			return ret;
		}
		ret = adc_channel_setup_dt(&adc_channels[i]);
		if (ret < 0) {
			LOG_ERR("Could not setup channel #%d (%d)\n", i, ret);
			return ret;
		}
	}

	/* 开机自动校准中点电压 */
	calibrate_mid_voltage();

	/* 启动ADC高速后台线程 */
	k_thread_create(&adc_tcb, adc_stack, K_THREAD_STACK_SIZEOF(adc_stack),
	                adc_loop_thread, NULL, NULL, NULL,
	                6, 0, K_NO_WAIT);

    return 0;
}

/* shell 查看三相电压 纯整型打印 */
int adc_test(void)
{
	adc_sample_all();
    LOG_INF("U:%4d V:%4d W:%4d | Mid:%d | RPM:%d Target:%d",
		bemf_volt[0], bemf_volt[1], bemf_volt[2], mid_voltage,
		act_rpm, set_rpm);
	return 0;
}

/* shell 命令处理 全部整型解析，消除*float*异常 */
static int _operator(const struct shell *sh, size_t argc, char **argv)
{
    int operation = atoi(argv[1]);

    if (operation == 0)
    {
        motor_running = false;
		motor_state = MOTOR_STATE_STOP;
        k_timer_stop(&comm_timer);
        set_commutation_step(99);
		zcd_counter = 0;
		total_comm_steps = 0;
		last_comm_time = 0;
		speed_integral = 0;
        shell_print(sh, "Motor STOPPED");
    }
    else if (operation == 1)
    {
		if (argc >= 3) {
			int rpm_set = atoi(argv[2]);
			if (rpm_set >= RPM_MIN && rpm_set <= RPM_MAX) {
				set_rpm = rpm_set;
				shell_print(sh, "Set target RPM: %d", set_rpm);
			} else {
				shell_print(sh, "RPM range %d ~ %d", RPM_MIN, RPM_MAX);
				return 0;
			}
		}

        if (motor_running)
        {
            shell_print(sh, "Motor already running");
            return 0;
        }

        motor_running = true;
        comm_step = 0;
        current_interval = START_INTERVAL_MS;
		motor_state = MOTOR_STATE_ALIGN;
		zcd_counter = 0;
		total_comm_steps = 0;
		last_comm_time = 0;
		speed_integral = 0;

        shell_print(sh, "Start rotor alignment %d ms", ALIGNMENT_TIME_MS);
        set_commutation_step(comm_step);
        k_msleep(ALIGNMENT_TIME_MS);

		motor_state = MOTOR_STATE_OPEN_LOOP;
        k_timer_start(&comm_timer, K_MSEC(current_interval), K_MSEC(current_interval));
        shell_print(sh, "Open-loop ramp-up, auto switch BEMF closed-loop");
		shell_print(sh, "Target RPM: %d", set_rpm);
    }
    else if(operation == 2)
    {
        adc_test();
    }
	else if(operation == 3)
	{
		if (argc >= 3) {
			int rpm_set = atoi(argv[2]);
			if (rpm_set >= RPM_MIN && rpm_set <= RPM_MAX) {
				set_rpm = rpm_set;
				shell_print(sh, "Update target RPM: %d", set_rpm);
			} else {
				shell_print(sh, "Valid RPM %d ~ %d", RPM_MIN, RPM_MAX);
			}
		} else {
			shell_print(sh, "Usage: operator num 3 <rpm>");
		}
	}
    else
    {
        shell_print(sh, "Commands:");
		shell_print(sh, "operator num 1 [rpm]  Start motor(set target rpm)");
		shell_print(sh, "operator num 0        Stop motor");
		shell_print(sh, "operator num 2        Read BEMF voltage + RPM");
		shell_print(sh, "operator num 3 <rpm>  Modify target runtime rpm");
    }
    return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(operator_commands,
    SHELL_CMD(num, NULL, "BLDC BEMF 6-step closed-loop + integer PI speed control", _operator),
    SHELL_SUBCMD_SET_END
);
SHELL_CMD_REGISTER(operator, &operator_commands, "BLDC High-Stability BEMF Controller", NULL);