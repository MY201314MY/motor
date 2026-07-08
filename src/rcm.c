#include "rcm.h"
#include <stm32g4xx_hal.h>
#include <stm32g4xx_ll_adc.h>
#include <math.h>
#include <zephyr/kernel.h>

static rcm_convert_t rcm_handle_array[RCM_MAX_CONV];
static uint8_t rcm_conversion_nb = 0;
static uint8_t rcm_array_index = 0;


int rcm_register_convert(rcm_convert_t *rcm)
{
    int ret = 0;
    if (NULL == rcm)
    {
        return -EINVAL;
    }
    else if (rcm_conversion_nb < RCM_MAX_CONV)
    {
        rcm_handle_array[rcm_conversion_nb] = *rcm;
        rcm_handle_array[rcm_conversion_nb].id = rcm_conversion_nb;
        rcm_conversion_nb++;

        if (0U == LL_ADC_IsEnabled(rcm->ADC))
        {
            LL_ADC_DisableIT_EOC(rcm->ADC);
            LL_ADC_ClearFlag_EOC(rcm->ADC);
            LL_ADC_DisableIT_JEOC(rcm->ADC);
            LL_ADC_ClearFlag_JEOC(rcm->ADC);

            LL_ADC_StartCalibration(rcm->ADC, LL_ADC_SINGLE_ENDED);
            while (1U == LL_ADC_IsCalibrationOnGoing(rcm->ADC));

            while (0U == LL_ADC_IsActiveFlag_ADRDY(rcm->ADC))
            {
                LL_ADC_Enable(rcm->ADC);
            }
        }
        LL_ADC_REG_SetSequencerLength(rcm->ADC, LL_ADC_REG_SEQ_SCAN_DISABLE);
        LL_ADC_SetChannelSamplingTime(
            rcm->ADC,
            __LL_ADC_DECIMAL_NB_TO_CHANNEL(rcm->channel),
            rcm->time
        );
    }
    else
    {
        ret = -ENOMEM;
    }
    return ret;
}

void rcm_read_ongoing_convert(void)
{
    uint32_t result;
    if (rcm_conversion_nb > 0u)
    {
        rcm_convert_t* pConv = &rcm_handle_array[rcm_array_index];
        result = LL_ADC_IsActiveFlag_EOC(pConv->ADC);
        if (result != 0U)
        {
            pConv->data = LL_ADC_REG_ReadConversionData12(pConv->ADC);
        }

        if (rcm_array_index == (rcm_conversion_nb - 1U))
            rcm_array_index = 0U;
        else
            rcm_array_index++;
    }
}

void rcm_exec_next_convert(void)
{
    if (rcm_conversion_nb > 0u)
    {
        rcm_convert_t* rcm = &rcm_handle_array[rcm_array_index];
        LL_ADC_REG_SetSequencerRanks(
            rcm->ADC,
            LL_ADC_REG_RANK_1,
            __LL_ADC_DECIMAL_NB_TO_CHANNEL(rcm->channel)
        );
        (void)LL_ADC_REG_ReadConversionData12(rcm->ADC);
        LL_ADC_ClearFlag_EOC(rcm->ADC);
        LL_ADC_REG_StartConversion(rcm->ADC);
    }
}

float adc_read_vbus_voltage(void)
{
    // V_sense = Vbus * R76 / (R68 + R76)
    const float R_UP = 169000.0f;
    const float R_DOWN = 18000.0f;
    const float DIV_COEFF = (R_UP + R_DOWN) / R_DOWN;
    const float V_REF = 3.3f;
    const uint16_t ADC_FULL_SCALE = 4095;

    rcm_convert_t* rcm = &rcm_handle_array[0];
    uint16_t raw_code = rcm->data >> 4;
    float sense_volt = (raw_code * V_REF) / ADC_FULL_SCALE;
    float vbus = sense_volt * DIV_COEFF;
    return vbus;
}

float adc_read_ntc_temperature(void)
{
    rcm_convert_t* rcm = &rcm_handle_array[1];
    const float R_FIX_DOWN = 4700.0f;
    const float V_REF = 3.3f;
    const uint16_t ADC_FULL_SCALE = 4095;
    const float B_VALUE = 3950.0f;
    const float R_NTC_25C = 10000.0f;
    const float T_25K = 25.0f + 273.15f;

    uint16_t raw_code = rcm->data >> 4;
    float sense_volt = (raw_code * V_REF) / ADC_FULL_SCALE;

    if (sense_volt <= 0.001f || sense_volt >= (V_REF - 0.001f))
    {
        return -999.0f;
    }

    float R_NTC = R_FIX_DOWN * ((V_REF / sense_volt) - 1.0f);

    if (R_NTC < 300.0f || R_NTC > 250000.0f)
    {
        return -999.0f;
    }

    float inv_T = (1.0f / T_25K) + (1.0f / B_VALUE) * logf(R_NTC / R_NTC_25C);
    float temp_c = (1.0f / inv_T) - 273.15f;

    if (temp_c < -40.0f) temp_c = -40.0f;
    if (temp_c > 125.0f) temp_c = 125.0f;

    return temp_c;
}

float adc_read_resistor_speed(void)
{
    rcm_convert_t* rcm = &rcm_handle_array[2];
    const uint16_t ADC_FULL_SCALE = 4095;

    uint16_t raw_code = rcm->data >> 4;
    float sense_volt = ((float)raw_code * 100.0f) / ((float)ADC_FULL_SCALE); /* percent */
    return sense_volt;
}
