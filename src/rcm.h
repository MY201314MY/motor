#ifndef RCM_H
#define RCM_H

#include <stdint.h>
#include <stdbool.h>
#include "stm32g4xx_hal.h"

#define RCM_MAX_CONV 3

typedef struct {
    ADC_TypeDef *ADC;
    uint32_t channel;
    uint32_t time;
    uint16_t data;
    uint8_t id;
} rcm_convert_t;

int rcm_register_convert(rcm_convert_t *regConv);
void rcm_exec_next_convert(void);
void rcm_read_ongoing_convert(void);

float adc_read_vbus_voltage(void);
float adc_read_ntc_temperature(void);
float adc_read_resistor_speed(void);

#endif