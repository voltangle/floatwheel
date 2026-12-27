#ifndef __DVC1124_APP_H
#define __DVC1124_APP_H

#include "n32l40x.h"
#include "i2c.h"
#include "DVC11XX.h"
#include "flag.h"
#include "Voltage.h"
#include "vesc_can.h"
#include "Temperature.h"
#include "Current.h"
#include "CellBalance.h"
#include "DVC1124_init.h"

typedef struct
{
	float 		Voltage;	//电池电压
	uint16_t	Single_Voltage_Raw[AFE_MAX_CELL_CNT];
	uint16_t	Single_Voltage[AFE_MAX_CELL_CNT];
	uint16_t	Single_Voltage_Last[AFE_MAX_CELL_CNT];
	uint16_t	Single_Voltage_Min;
	uint16_t	Single_Voltage_Max;
	float 		IC_Temp;	//芯片温度
	float		GP1_Temp;	//GP1温度电阻
	float		GP3_Temp;	//GP3温度电阻
	float		GP4_Temp;	//GP4温度电阻
	float       Current_CC1;//CC1电流
	float       Current_CC2;//CC2电流
}DVC1124_Type;

typedef struct
{
	uint32_t task_polls;
	uint32_t status_reads_ok;
	uint32_t vadc_ready;
	uint32_t voltage_reads_ok;
	uint32_t voltage_interval_ms;
	uint32_t period_write_errors;
	uint32_t cc2_ready;
	uint32_t cc2_reads_ok;
	uint32_t calibrated_current_samples;
	uint32_t resistance_calls;
	uint32_t calibration_gate_skips;
	uint8_t current_calibration_done;
} DVC1124_Sample_Diagnostics;

extern DVC1124_Type	DVC_1124;

void DVC1124_Task(void);
bool DVC1124_Has_Voltage_Sample(void);
void DVC1124_Get_Sample_Diagnostics(DVC1124_Sample_Diagnostics *diagnostics);
float GetPowerLevel(float battery_voltage);

#endif
