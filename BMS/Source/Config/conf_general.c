#include "conf_general.h"
#include "confparser.h"
#include "flash.h"
#include <string.h>

// place storage in retained SRAM2 region
storage_data storage __attribute__((section(".storage")));

const char hw_identifier[] __attribute__((section(".hw_identifier"), used)) = HW_IDENTIFIER;

void Config_Init()
{
	Flash_Init();

	if (storage.controller_id_init_flag != VAR_INIT_CODE ||
			storage.can_baud_rate_init_flag != VAR_INIT_CODE ||
			storage.conf_flash_write_cnt_init_flag != VAR_INIT_CODE)
	{
		Flash_Load_Storage();
	}

	if (storage.controller_id_init_flag != VAR_INIT_CODE)
	{
		storage.controller_id = HW_DEFAULT_ID;
		storage.controller_id_init_flag = VAR_INIT_CODE;
	}

	if (storage.can_baud_rate_init_flag != VAR_INIT_CODE) {
		storage.can_baud_rate = CONF_CAN_BAUD_RATE;
		storage.can_baud_rate_init_flag = VAR_INIT_CODE;
	}

	if (storage.conf_flash_write_cnt_init_flag != VAR_INIT_CODE) {
		storage.conf_flash_write_cnt = 0;
		storage.conf_flash_write_cnt_init_flag = VAR_INIT_CODE;
	}

	if (storage.config_init_flag != MAIN_CONFIG_T_SIGNATURE)
	{
		// The old permission word occupied the first four bytes appended to config.
		storage.user_permissions = 0;
		if(storage.config_init_flag == MAIN_CONFIG_T_SIGNATURE_PREV3)
		{
			memcpy(&storage.user_permissions, &storage.config.t_balance_ic_max,
				sizeof(storage.user_permissions));
		}
		storage.config.t_balance_ic_max = CONF_T_BALANCE_IC_MAX;
		storage.config.t_balance_ic_resume = CONF_T_BALANCE_IC_RESUME;
	}

	if (storage.config_init_flag == MAIN_CONFIG_T_SIGNATURE_PREV3 ||
		storage.config_init_flag == MAIN_CONFIG_T_SIGNATURE_PREV2)
	{
		storage.config_init_flag = MAIN_CONFIG_T_SIGNATURE;
	}
	else if (storage.config_init_flag == MAIN_CONFIG_T_SIGNATURE_PREV)
	{
		// Preserve existing configuration and initialize only newly added fields.
		storage.config.soc_idle_current_threshold_a = CONF_SOC_IDLE_CURRENT_THRESHOLD_A;
		storage.config.soc_idle_hold_time_s = CONF_SOC_IDLE_HOLD_TIME_S;
		storage.config_init_flag = MAIN_CONFIG_T_SIGNATURE;
	}
	else if (storage.config_init_flag == MAIN_CONFIG_T_SIGNATURE_LEGACY)
	{
		// Preserve existing configuration and initialize only newly added fields.
		storage.config.battery_capacity_ah = CONF_BATTERY_CAPACITY_AH;
		storage.config.soc_full_cell_voltage = CONF_SOC_FULL_CELL_VOLTAGE;
		storage.config.soc_full_current = CONF_SOC_FULL_CURRENT;
		storage.config.soc_full_hold_time_s = CONF_SOC_FULL_HOLD_TIME_S;
		storage.config.soc_idle_current_threshold_a = CONF_SOC_IDLE_CURRENT_THRESHOLD_A;
		storage.config.soc_idle_hold_time_s = CONF_SOC_IDLE_HOLD_TIME_S;
		storage.config_init_flag = MAIN_CONFIG_T_SIGNATURE;
	}
	else if (storage.config_init_flag != MAIN_CONFIG_T_SIGNATURE) {
		confparser_set_defaults_main_config_t((main_config_t*)(&storage.config));
		storage.config_init_flag = MAIN_CONFIG_T_SIGNATURE;
		storage.config.controller_id = storage.controller_id;
		storage.config.can_baud_rate = storage.can_baud_rate;
	}
}
