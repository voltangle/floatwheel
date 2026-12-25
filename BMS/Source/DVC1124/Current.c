/******************************************************************************
;  *   	@MCU				 STM32F103C8T6
;  *   	@Create Date         2023.01.20
;  *    @Official website		 http://www.devechip.com/
;  *----------------------Abstract Description---------------------------------
;  *			          AFE电流计算处理                              		
******************************************************************************/
#include "Current.h"
#include <stdint.h>

#define CC2_ZERO_CAL_SAMPLE_COUNT 32
#define CC2_ZERO_CAL_TRIM_COUNT 4

static float cc2_zero_samples[CC2_ZERO_CAL_SAMPLE_COUNT];
static uint8_t cc2_zero_sample_count;
static float cc2_zero_offset_a;
static bool cc2_zero_calibration_done;

bool DVC11XX_Current_Zero_Calibration_Is_Done(void)
{
	return cc2_zero_calibration_done;
}

void DVC11XX_Current_Zero_Calibration_Reset(void)
{
	if(!cc2_zero_calibration_done)
	{
		cc2_zero_sample_count = 0;
	}
}

void DVC11XX_Current_Zero_Calibration_Add_Sample(float current_a)
{
	float sorted[CC2_ZERO_CAL_SAMPLE_COUNT];
	float sum = 0.0f;
	uint8_t i, j;

	if(cc2_zero_calibration_done)
	{
		return;
	}

	cc2_zero_samples[cc2_zero_sample_count++] = current_a;
	if(cc2_zero_sample_count < CC2_ZERO_CAL_SAMPLE_COUNT)
	{
		return;
	}

	for(i = 0; i < CC2_ZERO_CAL_SAMPLE_COUNT; i++)
	{
		float value = cc2_zero_samples[i];
		j = i;
		while(j > 0 && sorted[j - 1] > value)
		{
			sorted[j] = sorted[j - 1];
			j--;
		}
		sorted[j] = value;
	}

	for(i = CC2_ZERO_CAL_TRIM_COUNT;
		i < CC2_ZERO_CAL_SAMPLE_COUNT - CC2_ZERO_CAL_TRIM_COUNT;
		i++)
	{
		sum += sorted[i];
	}
	cc2_zero_offset_a = sum /
		(float)(CC2_ZERO_CAL_SAMPLE_COUNT - 2 * CC2_ZERO_CAL_TRIM_COUNT);
	cc2_zero_calibration_done = true;
}

float DVC11XX_Apply_Current_Zero_Offset(float current_a)
{
	return current_a - cc2_zero_offset_a;
}

/////////////////////////////////////////////////////////////////////////////


//通过过滤器CC1的采样值来计算电流 
//相关寄存器 R2~R3
float DVC11XX_Calc_CurrentWithCC1(float senseResistance_mR){
	s16 swValue=(g_AfeRegs.R2_3.CC1_H<<8)|g_AfeRegs.R2_3.CC1_L;
	return swValue*_lsbCC1*1000.0f/senseResistance_mR; //返回电流值（单位A）
}	


//通过过滤器CC2的采样值来计算电流 
//相关寄存器 R4~R6
float DVC11XX_Calc_CurrentWithCC2(float senseResistance_mR){
	s32 iValue=((g_AfeRegs.R4_6.CC2_H<<12)|(g_AfeRegs.R4_6.CC2_M<<4)|g_AfeRegs.R4_6.CC2_L);
  if(iValue&0x80000) iValue|=0xFFF00000; //若为负数则补足32位补码	
	return iValue*_lsbCC2*1000.0f/senseResistance_mR; //返回电流值（单位A）
}
