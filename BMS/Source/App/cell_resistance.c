#include "cell_resistance.h"
#include "flash.h"

#include <math.h>
#include <string.h>

#define RESISTANCE_HISTORY_SIZE       5
#define RESISTANCE_MIN_CURRENT_STEP_A 5.0f
#define RESISTANCE_CURRENT_STABLE_A   2.0f
#define RESISTANCE_RESPONSE_DELAY_MS  1000u
#define RESISTANCE_POST_SAMPLE_COUNT  1
#define RESISTANCE_MAX_SAMPLE_GAP_MS  5000u
#define RESISTANCE_MIN_MILLIOHMS      0.1f
#define RESISTANCE_MAX_MILLIOHMS      100.0f
#define RESISTANCE_BASELINE_ALPHA     0.2f

typedef struct
{
	float resistance_milliohms;
	float temperature_c;
	bool has_temperature;
} history_sample_t;

typedef struct
{
	bool valid;
	uint8_t count;
	uint8_t next;
	history_sample_t values[RESISTANCE_HISTORY_SIZE];
} cell_history_t;

typedef struct
{
	bool valid;
	float current_a;
	float voltage_mv[CELL_RESISTANCE_MAX_CELLS];
} baseline_t;

typedef struct
{
	bool active;
	uint64_t response_end_ms;
	float baseline_current_a;
	float baseline_voltage_mv[CELL_RESISTANCE_MAX_CELLS];
	float target_current_a;
	float post_current_sum_a;
	float post_voltage_sum_mv[CELL_RESISTANCE_MAX_CELLS];
	float post_temperature_sum_c;
	bool post_temperature_valid;
	uint8_t post_count;
} candidate_t;

static cell_history_t histories[CELL_RESISTANCE_MAX_CELLS];
static baseline_t baseline;
static candidate_t candidate;
static bool have_previous_time;
static uint64_t previous_time_ms;
static cell_resistance_diagnostics_t diagnostics;

static void add_sample(uint8_t cell_index, float resistance_milliohms,
		float temperature_c, bool has_temperature);

void BMS_Cell_Resistance_Init(void)
{
	cell_resistance_journal_entry_t entries[
		CELL_RESISTANCE_JOURNAL_MAX_ENTRIES];
	uint8_t count = 0;
	uint8_t entry_index;

	memset(histories, 0, sizeof(histories));
	memset(&baseline, 0, sizeof(baseline));
	memset(&candidate, 0, sizeof(candidate));
	memset(&diagnostics, 0, sizeof(diagnostics));
	have_previous_time = false;
	previous_time_ms = 0;

	if(!Flash_Load_Cell_Resistance_Journal(entries, &count))
	{
		diagnostics.journal_write_failures++;
		return;
	}

	for(entry_index = 0; entry_index < count; entry_index++)
	{
		uint8_t cell_index;
		for(cell_index = 0; cell_index < CELL_RESISTANCE_MAX_CELLS;
			 cell_index++)
		{
			if((entries[entry_index].valid_mask & (1u << cell_index)) != 0)
			{
				float temperature_c =
					(float)entries[entry_index].temperature_deci_c / 10.0f;
				add_sample(cell_index,
					(float)entries[entry_index].
						resistance_centi_milliohms[cell_index] / 100.0f,
					temperature_c, entries[entry_index].has_temperature);
			}
		}
	}
}

static void seed_baseline(const uint16_t *voltage_mv, uint8_t cell_count,
		float current_a)
{
	uint8_t i;

	baseline.current_a = current_a;
	for(i = 0; i < cell_count; i++)
	{
		baseline.voltage_mv[i] = (float)voltage_mv[i];
	}
	baseline.valid = true;
	diagnostics.baseline_current_a = current_a;
}

static void add_sample(uint8_t cell_index, float resistance_milliohms,
		float temperature_c, bool has_temperature)
{
	cell_history_t *history = &histories[cell_index];

	history->values[history->next].resistance_milliohms =
		resistance_milliohms;
	history->values[history->next].temperature_c = temperature_c;
	history->values[history->next].has_temperature = has_temperature;
	history->next = (uint8_t)((history->next + 1u) %
		RESISTANCE_HISTORY_SIZE);
	if(history->count < RESISTANCE_HISTORY_SIZE)
	{
		history->count++;
	}
	history->valid = true;
}

static void finish_candidate(const uint16_t *voltage_mv, uint8_t cell_count,
		float current_a, uint64_t time_ms)
{
	cell_resistance_journal_entry_t journal_entry;
	float delta_current_a = candidate.post_current_sum_a /
		(float)candidate.post_count - candidate.baseline_current_a;
	float temperature_c = candidate.post_temperature_sum_c /
		(float)candidate.post_count;
	bool accepted = false;
	uint8_t i;

	memset(&journal_entry, 0, sizeof(journal_entry));
	journal_entry.timestamp_ms = (uint32_t)time_ms;
	journal_entry.delta_current_ma =
		(int32_t)(delta_current_a * 1000.0f +
			(delta_current_a >= 0.0f ? 0.5f : -0.5f));
	journal_entry.has_temperature = candidate.post_temperature_valid;
	if(candidate.post_temperature_valid)
	{
		journal_entry.temperature_deci_c =
			(int16_t)(temperature_c * 10.0f +
				(temperature_c >= 0.0f ? 0.5f : -0.5f));
	}

	if(delta_current_a >= RESISTANCE_MIN_CURRENT_STEP_A)
	{
		for(i = 0; i < cell_count; i++)
		{
			float post_voltage_mv = candidate.post_voltage_sum_mv[i] /
				(float)candidate.post_count;
			float resistance_milliohms =
				-(post_voltage_mv - candidate.baseline_voltage_mv[i]) /
				delta_current_a;

			if(isfinite(resistance_milliohms) &&
				 resistance_milliohms >= RESISTANCE_MIN_MILLIOHMS &&
				 resistance_milliohms <= RESISTANCE_MAX_MILLIOHMS)
			{
				add_sample(i, resistance_milliohms, temperature_c,
					candidate.post_temperature_valid);
				journal_entry.valid_mask |= 1u << i;
				journal_entry.resistance_centi_milliohms[i] =
					(uint16_t)(resistance_milliohms * 100.0f + 0.5f);
				accepted = true;
			}
		}
	}
	if(accepted)
	{
		diagnostics.accepted_events++;
		if(!Flash_Append_Cell_Resistance_Journal(&journal_entry))
		{
			diagnostics.journal_write_failures++;
		}
	}

	candidate.active = false;
	seed_baseline(voltage_mv, cell_count, current_a);
}

void BMS_Cell_Resistance_Update(const uint16_t *cell_voltage_mv,
		uint8_t cell_count, float current_a, uint64_t time_ms,
		uint32_t balancing_mask, float pack_temperature_c)
{
	uint8_t i;
	diagnostics.updates++;

	if(cell_voltage_mv == 0 || cell_count == 0 ||
		 cell_count > CELL_RESISTANCE_MAX_CELLS || !isfinite(current_a))
	{
		diagnostics.invalid_sample_resets++;
		candidate.active = false;
		baseline.valid = false;
		return;
	}

	if(have_previous_time &&
		 (time_ms <= previous_time_ms ||
		  time_ms - previous_time_ms > RESISTANCE_MAX_SAMPLE_GAP_MS))
	{
		diagnostics.sample_gap_resets++;
		candidate.active = false;
		baseline.valid = false;
	}
	have_previous_time = true;
	previous_time_ms = time_ms;

	/* Balancing changes individual cell voltages independently of pack current. */
	if(balancing_mask != 0)
	{
		diagnostics.balancing_samples_skipped++;
		candidate.active = false;
		baseline.valid = false;
		return;
	}

	for(i = 0; i < cell_count; i++)
	{
		if(cell_voltage_mv[i] < 2500u || cell_voltage_mv[i] > 5000u)
		{
			diagnostics.invalid_sample_resets++;
			candidate.active = false;
			baseline.valid = false;
			return;
		}
	}

	if(!baseline.valid)
	{
		seed_baseline(cell_voltage_mv, cell_count, current_a);
		diagnostics.last_current_a = current_a;
		diagnostics.last_delta_current_a = 0.0f;
		return;
	}

	diagnostics.last_current_a = current_a;
	diagnostics.baseline_current_a = baseline.current_a;
	diagnostics.last_delta_current_a = current_a - baseline.current_a;

	if(candidate.active)
	{
		if(fabsf(current_a - candidate.target_current_a) >
			 RESISTANCE_CURRENT_STABLE_A)
		{
			diagnostics.unstable_aborts++;
			candidate.active = false;
			seed_baseline(cell_voltage_mv, cell_count, current_a);
			return;
		}

		if(time_ms >= candidate.response_end_ms)
		{
			candidate.post_current_sum_a += current_a;
			if(isfinite(pack_temperature_c) &&
				 pack_temperature_c >= -40.0f &&
				 pack_temperature_c <= 125.0f)
			{
				candidate.post_temperature_sum_c += pack_temperature_c;
			}
			else
			{
				candidate.post_temperature_valid = false;
			}
			for(i = 0; i < cell_count; i++)
			{
				candidate.post_voltage_sum_mv[i] +=
					(float)cell_voltage_mv[i];
			}
			candidate.post_count++;

			if(candidate.post_count >= RESISTANCE_POST_SAMPLE_COUNT)
			{
				finish_candidate(cell_voltage_mv, cell_count, current_a,
					time_ms);
			}
		}
		return;
	}

	/*
	 * DVC1124 current is positive on discharge. A rising load is required;
	 * this avoids mixing charge and discharge pulse behavior.
	 */
	if(current_a - baseline.current_a >= RESISTANCE_MIN_CURRENT_STEP_A)
	{
		candidate.active = true;
		diagnostics.candidates++;
		candidate.response_end_ms = time_ms +
			RESISTANCE_RESPONSE_DELAY_MS;
		candidate.baseline_current_a = baseline.current_a;
		candidate.target_current_a = current_a;
		candidate.post_current_sum_a = 0.0f;
		candidate.post_temperature_sum_c = 0.0f;
		candidate.post_temperature_valid = true;
		candidate.post_count = 0;
		for(i = 0; i < cell_count; i++)
		{
			candidate.baseline_voltage_mv[i] = baseline.voltage_mv[i];
			candidate.post_voltage_sum_mv[i] = 0.0f;
		}
		return;
	}

	baseline.current_a += RESISTANCE_BASELINE_ALPHA *
		(current_a - baseline.current_a);
	for(i = 0; i < cell_count; i++)
	{
		baseline.voltage_mv[i] += RESISTANCE_BASELINE_ALPHA *
			((float)cell_voltage_mv[i] - baseline.voltage_mv[i]);
	}
}

void BMS_Cell_Resistance_Get_Diagnostics(
		cell_resistance_diagnostics_t *result)
{
	if(result != 0)
	{
		*result = diagnostics;
		result->candidate_active = candidate.active;
	}
}

bool BMS_Cell_Resistance_Get(uint8_t cell_index,
		cell_resistance_result_t *result)
{
	history_sample_t sorted[RESISTANCE_HISTORY_SIZE];
	cell_history_t *history;
	uint8_t i, j;

	if(cell_index >= CELL_RESISTANCE_MAX_CELLS || result == 0)
	{
		return false;
	}

	history = &histories[cell_index];
	result->sample_count = history->count;
	result->median_milliohms = 0.0f;
	result->spread_milliohms = 0.0f;
	result->median_temperature_c = 0.0f;
	result->has_temperature = false;
	if(!history->valid || history->count == 0)
	{
		return false;
	}

	for(i = 0; i < history->count; i++)
	{
		sorted[i] = history->values[i];
	}

	for(i = 1; i < history->count; i++)
	{
		history_sample_t value = sorted[i];
		j = i;
		while(j > 0 &&
			 sorted[j - 1].resistance_milliohms >
			 value.resistance_milliohms)
		{
			sorted[j] = sorted[j - 1];
			j--;
		}
		sorted[j] = value;
	}

	if(history->count & 1u)
	{
		uint8_t median_index = history->count / 2u;
		result->median_milliohms =
			sorted[median_index].resistance_milliohms;
		result->median_temperature_c = sorted[median_index].temperature_c;
		result->has_temperature = sorted[median_index].has_temperature;
	}
	else
	{
		uint8_t lower_index = history->count / 2u - 1u;
		uint8_t upper_index = history->count / 2u;
		result->median_milliohms =
			(sorted[lower_index].resistance_milliohms +
			 sorted[upper_index].resistance_milliohms) * 0.5f;
		result->has_temperature = sorted[lower_index].has_temperature &&
			sorted[upper_index].has_temperature;
		result->median_temperature_c =
			(sorted[lower_index].temperature_c +
			 sorted[upper_index].temperature_c) * 0.5f;
	}
	result->spread_milliohms =
		sorted[history->count - 1u].resistance_milliohms -
		sorted[0].resistance_milliohms;
	return true;
}
