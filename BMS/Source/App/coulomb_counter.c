#include "coulomb_counter.h"
#include "flash.h"
#include "vesc_can.h"
#include <math.h>

enum
{
	COUNTER_NET_AH,
	COUNTER_NET_WH,
	COUNTER_CHARGE_AH,
	COUNTER_CHARGE_WH,
	COUNTER_DISCHARGE_AH,
	COUNTER_DISCHARGE_WH,
	COUNTER_COUNT
};

// Keep small sample increments at high lifetime totals. Flash and CAN stay float.
static double counters[COUNTER_COUNT];
static float previous_current_a;
static float previous_voltage_v;
static uint64_t previous_time_ms;
static bool have_previous_sample;

static void BMS_Counter_Publish(void)
{
	VESC_CAN_DATA.pBMS_AH_WH->Ah_Counter.f = counters[COUNTER_NET_AH];
	VESC_CAN_DATA.pBMS_AH_WH->Wh_Counter.f = counters[COUNTER_NET_WH];
	VESC_CAN_DATA.pBMS_AH_WH_CHG_TOTAL->Ah_Charge_Total.f = counters[COUNTER_CHARGE_AH];
	VESC_CAN_DATA.pBMS_AH_WH_CHG_TOTAL->Wh_Charge_Total.f = counters[COUNTER_CHARGE_WH];
	VESC_CAN_DATA.pBMS_AH_WH_DIS_TOTAL->Ah_Discharge_Total.f = counters[COUNTER_DISCHARGE_AH];
	VESC_CAN_DATA.pBMS_AH_WH_DIS_TOTAL->Wh_Discharge_Total.f = counters[COUNTER_DISCHARGE_WH];
}

void BMS_Counter_Init(void)
{
	float saved[COUNTER_COUNT];
	bool loaded = Flash_Load_Counters(saved);
	uint32_t i;
	for(i = 0; i < COUNTER_COUNT; i++)
	{
		counters[i] = loaded ? saved[i] : 0.0;
	}
	have_previous_sample = false;
	BMS_Counter_Publish();
}

void BMS_Counter_Update(float current_a, float voltage_v, uint64_t time_ms)
{
	float dt_hours;
	float avg_current;
	float avg_power;
	float delta_ah;
	float delta_wh;

	if(!have_previous_sample || time_ms <= previous_time_ms)
	{
		previous_current_a = current_a;
		previous_voltage_v = voltage_v;
		previous_time_ms = time_ms;
		have_previous_sample = true;
		return;
	}

	dt_hours = (float)(time_ms - previous_time_ms) / 3600000.0f;
	avg_current = (previous_current_a + current_a) * 0.5f;
	avg_power = (previous_current_a * previous_voltage_v + current_a * voltage_v) * 0.5f;
	delta_ah = avg_current * dt_hours;
	delta_wh = avg_power * dt_hours;

	counters[COUNTER_NET_AH] += delta_ah;
	counters[COUNTER_NET_WH] += delta_wh;
	if(avg_current < 0.0f)
	{
		counters[COUNTER_CHARGE_AH] += -delta_ah;
		counters[COUNTER_CHARGE_WH] += -delta_wh;
	}
	else
	{
		counters[COUNTER_DISCHARGE_AH] += delta_ah;
		counters[COUNTER_DISCHARGE_WH] += delta_wh;
	}

	previous_current_a = current_a;
	previous_voltage_v = voltage_v;
	previous_time_ms = time_ms;
	BMS_Counter_Publish();
}

void BMS_Counter_Save(void)
{
	float saved[COUNTER_COUNT];
	for(uint32_t i = 0; i < COUNTER_COUNT; i++)
	{
		saved[i] = (float)counters[i];
	}
	(void)Flash_Save_Counters(saved);
}

bms_lifetime_stats_t BMS_Counter_Stats(float capacity_ah)
{
	bms_lifetime_stats_t stats = {
		.charged_ah = counters[COUNTER_CHARGE_AH],
		.discharged_ah = counters[COUNTER_DISCHARGE_AH],
		.charged_wh = counters[COUNTER_CHARGE_WH],
		.discharged_wh = counters[COUNTER_DISCHARGE_WH],
		.equivalent_cycles = NAN
	};
	if(isfinite(capacity_ah) && capacity_ah > 0.0f)
	{
		stats.equivalent_cycles = (stats.charged_ah + stats.discharged_ah) /
			(2.0 * capacity_ah);
	}
	return stats;
}

void BMS_Counter_Reset(bool reset_ah, bool reset_wh)
{
	if(reset_ah)
	{
		counters[COUNTER_NET_AH] = 0.0f;
	}
	if(reset_wh)
	{
		counters[COUNTER_NET_WH] = 0.0f;
	}
	BMS_Counter_Publish();
}
