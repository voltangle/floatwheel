#ifndef CELL_RESISTANCE_H
#define CELL_RESISTANCE_H

#include <stdbool.h>
#include <stdint.h>

#define CELL_RESISTANCE_MAX_CELLS 24
#define CELL_RESISTANCE_JOURNAL_MAX_ENTRIES 5

typedef struct
{
	uint32_t timestamp_ms;
	uint32_t valid_mask;
	int32_t delta_current_ma;
	int16_t temperature_deci_c;
	bool has_temperature;
	uint16_t resistance_centi_milliohms[CELL_RESISTANCE_MAX_CELLS];
} cell_resistance_journal_entry_t;

typedef struct
{
	float median_milliohms;
	float spread_milliohms;
	float median_temperature_c;
	uint8_t sample_count;
	bool has_temperature;
} cell_resistance_result_t;

typedef struct
{
	uint32_t updates;
	uint32_t candidates;
	uint32_t accepted_events;
	uint32_t unstable_aborts;
	uint32_t balancing_samples_skipped;
	uint32_t sample_gap_resets;
	uint32_t invalid_sample_resets;
	uint32_t journal_write_failures;
	bool candidate_active;
	float last_current_a;
	float baseline_current_a;
	float last_delta_current_a;
} cell_resistance_diagnostics_t;

void BMS_Cell_Resistance_Init(void);

/*
 * current_a uses the DVC1124 internal sign convention: positive is discharge.
 * Cell voltages are uncorrected millivolts from the AFE.
 */
void BMS_Cell_Resistance_Update(const uint16_t *cell_voltage_mv,
		uint8_t cell_count, float current_a, uint64_t time_ms,
		uint32_t balancing_mask, float pack_temperature_c);

bool BMS_Cell_Resistance_Get(uint8_t cell_index,
		cell_resistance_result_t *result);

void BMS_Cell_Resistance_Get_Diagnostics(
		cell_resistance_diagnostics_t *diagnostics);

#endif
