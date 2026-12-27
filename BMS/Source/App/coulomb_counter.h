#ifndef COULOMB_COUNTER_H
#define COULOMB_COUNTER_H

#include <stdbool.h>
#include <stdint.h>

typedef struct
{
	double charged_ah;
	double discharged_ah;
	double charged_wh;
	double discharged_wh;
	double equivalent_cycles;
} bms_lifetime_stats_t;

bms_lifetime_stats_t BMS_Counter_Stats(float capacity_ah);
void BMS_Counter_Init(void);
void BMS_Counter_Update(float current_a, float voltage_v, uint64_t time_ms);
void BMS_Counter_Save(void);
void BMS_Counter_Reset(bool reset_ah, bool reset_wh);

#endif
