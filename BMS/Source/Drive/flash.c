#include "flash.h"
#include "buffer.h"
#include "crc.h"
#include "flag.h"
#include <string.h>
#include <math.h>
#include <stddef.h>

typedef char flash_storage_fits_one_page[
	sizeof(storage_data) <= FLASH_PAGE_SIZE ? 1 : -1];

#define FLASH_RESISTANCE_JOURNAL_MAGIC 0x5245534AU
#define FLASH_RESISTANCE_JOURNAL_COMMIT 0x434F4D54U

typedef struct
{
	uint32_t magic;
	uint32_t sequence;
	uint32_t timestamp_ms;
	uint32_t valid_mask;
	int32_t delta_current_ma;
	int16_t temperature_deci_c;
	uint16_t has_temperature;
	uint16_t resistance_centi_milliohms[CELL_RESISTANCE_MAX_CELLS];
	uint16_t checksum;
	uint16_t reserved;
	uint32_t commit;
} flash_resistance_record_t;

#define FLASH_RESISTANCE_RECORD_COUNT \
	((FLASH_RESISTANCE_JOURNAL_END_ADDRESS - \
	  FLASH_RESISTANCE_JOURNAL_START_ADDRESS) / \
	 sizeof(flash_resistance_record_t))

typedef char flash_resistance_record_size_is_word_aligned[
	(sizeof(flash_resistance_record_t) % sizeof(uint32_t)) == 0 ? 1 : -1];

static uint32_t resistance_journal_next_sequence;

// place storage in retained SRAM2 region
uint32_t bootloader_trigger __attribute__((section(".bootloader_trigger")));

void Flash_Init(void)
{
	FLASH_ClockInit();
}

bool Flash_Erase(uint32_t start, uint32_t end)
{
	uint32_t addr;
	FLASH_Unlock();

	for(addr = start; addr < end; addr += FLASH_PAGE_SIZE)
	{
		if(FLASH_EraseOnePage(addr) != FLASH_COMPL)
		{
			FLASH_Lock();
			return false;
		}
	}

	FLASH_Lock();
	return true;
}

bool Flash_Write(uint32_t start, uint32_t *data, uint32_t len)
{
	uint32_t ofs;
	FLASH_Unlock();

	for(ofs = 0; ofs < len; ofs += 4)
	{
		if(FLASH_ProgramWord(start + ofs, data[ofs>>2]) != FLASH_COMPL)
		{
			FLASH_Lock();
			return false;
		}
	}

	FLASH_Lock();
	return true;
}

bool Flash_Erase_Storage(void)
{
	return Flash_Erase(FLASH_STORAGE_START_ADDRESS, FLASH_CONFIG_STORAGE_END_ADDRESS);
}

typedef struct
{
	uint32_t magic;
	uint32_t version;
	float counters[6]; // net Ah/Wh, charge Ah/Wh, discharge Ah/Wh
	uint32_t checksum;
} flash_counter_record;

#define FLASH_COUNTER_MAGIC 0x434E5452U
#define FLASH_COUNTER_VERSION 1U

static uint32_t Flash_Counter_Checksum(const flash_counter_record *record)
{
	const uint8_t *bytes = (const uint8_t*)record;
	uint32_t checksum = 0xA5C39E71U;
	uint32_t i;
	for(i = 0; i < 32; i++)
	{
		checksum = (checksum << 5) | (checksum >> 27);
		checksum ^= bytes[i];
	}
	return checksum;
}

bool Flash_Save_Counters(const float counters[6])
{
	flash_counter_record record;
	uint32_t i;
	record.magic = FLASH_COUNTER_MAGIC;
	record.version = FLASH_COUNTER_VERSION;
	for(i = 0; i < 6; i++)
	{
		record.counters[i] = counters[i];
	}
	record.checksum = Flash_Counter_Checksum(&record);
	return Flash_Erase(FLASH_COUNTER_STORAGE_ADDRESS, FLASH_STORAGE_END_ADDRESS) &&
		Flash_Write(FLASH_COUNTER_STORAGE_ADDRESS, (uint32_t*)&record, sizeof(record));
}

bool Flash_Load_Counters(float counters[6])
{
	const flash_counter_record *record = (const flash_counter_record*)FLASH_COUNTER_STORAGE_ADDRESS;
	uint32_t i;
	if(record->magic != FLASH_COUNTER_MAGIC ||
		record->version != FLASH_COUNTER_VERSION ||
		record->checksum != Flash_Counter_Checksum(record))
	{
		return false;
	}
	for(i = 0; i < 6; i++)
	{
		if(!isfinite(record->counters[i]) ||
			(record->counters[i] < 0.0f && (i == 2 || i == 3 || i == 4 || i == 5)))
		{
			return false;
		}
		counters[i] = record->counters[i];
	}
	return true;
}

static bool Flash_Resistance_Record_Is_Valid(
		const flash_resistance_record_t *record)
{
	uint16_t i;
	uint32_t valid_cell_mask = (1u << CELL_RESISTANCE_MAX_CELLS) - 1u;

	if(record->magic != FLASH_RESISTANCE_JOURNAL_MAGIC ||
		 record->commit != FLASH_RESISTANCE_JOURNAL_COMMIT ||
		 record->sequence == 0 ||
		 record->has_temperature > 1u ||
		 (record->valid_mask & ~valid_cell_mask) != 0 ||
		 record->checksum != crc16((unsigned char*)record,
			 (unsigned int)offsetof(flash_resistance_record_t, checksum)))
	{
		return false;
	}

	for(i = 0; i < CELL_RESISTANCE_MAX_CELLS; i++)
	{
		if((record->valid_mask & (1u << i)) != 0 &&
			 (record->resistance_centi_milliohms[i] < 10u ||
			  record->resistance_centi_milliohms[i] > 10000u))
		{
			return false;
		}
	}
	return true;
}

static bool Flash_Resistance_Sequence_Is_Newer(uint32_t first,
		uint32_t second)
{
	return (int32_t)(first - second) > 0;
}

static void Flash_Resistance_Insert_Latest(
		cell_resistance_journal_entry_t *entries, uint8_t *count,
		uint32_t *sequences, const flash_resistance_record_t *record)
{
	uint8_t pos;
	uint8_t i;

	if(*count == CELL_RESISTANCE_JOURNAL_MAX_ENTRIES &&
		 !Flash_Resistance_Sequence_Is_Newer(record->sequence,
			 sequences[0]))
	{
		return;
	}

	pos = *count;
	if(pos == CELL_RESISTANCE_JOURNAL_MAX_ENTRIES)
	{
		pos--;
	}
	else
	{
		(*count)++;
	}
	while(pos > 0 &&
		 Flash_Resistance_Sequence_Is_Newer(record->sequence,
			 sequences[pos - 1u]))
	{
		if(pos < CELL_RESISTANCE_JOURNAL_MAX_ENTRIES)
		{
			entries[pos] = entries[pos - 1u];
			sequences[pos] = sequences[pos - 1u];
		}
		pos--;
	}

	entries[pos].timestamp_ms = record->timestamp_ms;
	entries[pos].valid_mask = record->valid_mask;
	entries[pos].delta_current_ma = record->delta_current_ma;
	entries[pos].temperature_deci_c = record->temperature_deci_c;
	entries[pos].has_temperature = record->has_temperature != 0;
	for(i = 0; i < CELL_RESISTANCE_MAX_CELLS; i++)
	{
		entries[pos].resistance_centi_milliohms[i] =
			record->resistance_centi_milliohms[i];
	}
	sequences[pos] = record->sequence;
}

bool Flash_Load_Cell_Resistance_Journal(
		cell_resistance_journal_entry_t entries[CELL_RESISTANCE_JOURNAL_MAX_ENTRIES],
		uint8_t *count)
{
	uint32_t sequences[CELL_RESISTANCE_JOURNAL_MAX_ENTRIES] = {0};
	uint32_t newest_sequence = 0;
	uint8_t loaded_count = 0;
	uint32_t slot;

	if(entries == 0 || count == 0)
	{
		return false;
	}
	memset(entries, 0,
		sizeof(cell_resistance_journal_entry_t) *
		CELL_RESISTANCE_JOURNAL_MAX_ENTRIES);

	for(slot = 0; slot < FLASH_RESISTANCE_RECORD_COUNT; slot++)
	{
		const flash_resistance_record_t *record =
			(const flash_resistance_record_t*)
			(FLASH_RESISTANCE_JOURNAL_START_ADDRESS +
			 slot * sizeof(flash_resistance_record_t));
		if(Flash_Resistance_Record_Is_Valid(record))
		{
			Flash_Resistance_Insert_Latest(entries, &loaded_count,
				sequences, record);
			if(newest_sequence == 0 ||
				 Flash_Resistance_Sequence_Is_Newer(record->sequence,
					 newest_sequence))
			{
				newest_sequence = record->sequence;
			}
		}
	}

	*count = loaded_count;
	resistance_journal_next_sequence = newest_sequence;
	return true;
}

static bool Flash_Resistance_Write_Record(uint32_t address,
		const cell_resistance_journal_entry_t *entry, uint32_t sequence)
{
	flash_resistance_record_t record;
	uint32_t commit = FLASH_RESISTANCE_JOURNAL_COMMIT;
	uint16_t i;

	memset(&record, 0xFF, sizeof(record));
	record.magic = FLASH_RESISTANCE_JOURNAL_MAGIC;
	record.sequence = sequence;
	record.timestamp_ms = entry->timestamp_ms;
	record.valid_mask = entry->valid_mask;
	record.delta_current_ma = entry->delta_current_ma;
	record.temperature_deci_c = entry->temperature_deci_c;
	record.has_temperature = entry->has_temperature ? 1u : 0u;
	for(i = 0; i < CELL_RESISTANCE_MAX_CELLS; i++)
	{
		record.resistance_centi_milliohms[i] =
			entry->resistance_centi_milliohms[i];
	}
	record.checksum = crc16((unsigned char*)&record,
		(unsigned int)offsetof(flash_resistance_record_t, checksum));
	record.reserved = 0xFFFFu;
	record.commit = 0xFFFFFFFFu;

	if(!Flash_Write(address, (uint32_t*)&record,
			(uint32_t)offsetof(flash_resistance_record_t, commit)))
	{
		return false;
	}
	return Flash_Write(address +
		(uint32_t)offsetof(flash_resistance_record_t, commit),
		&commit, sizeof(commit));
}

bool Flash_Append_Cell_Resistance_Journal(
		const cell_resistance_journal_entry_t *entry)
{
	cell_resistance_journal_entry_t latest[CELL_RESISTANCE_JOURNAL_MAX_ENTRIES];
	uint8_t latest_count = 0;
	uint32_t free_address = 0;
	uint32_t slot;
	uint32_t sequence;

	if(entry == 0 || entry->valid_mask == 0 ||
		 (entry->valid_mask &
		  ~((1u << CELL_RESISTANCE_MAX_CELLS) - 1u)) != 0)
	{
		return false;
	}
	if(!Flash_Load_Cell_Resistance_Journal(latest, &latest_count))
	{
		return false;
	}

	for(slot = 0; slot < FLASH_RESISTANCE_RECORD_COUNT; slot++)
	{
		uint32_t address = FLASH_RESISTANCE_JOURNAL_START_ADDRESS +
			slot * sizeof(flash_resistance_record_t);
		const uint32_t *words = (const uint32_t*)address;
		uint32_t word;
		bool erased = true;
		for(word = 0; word < sizeof(flash_resistance_record_t) /
			 sizeof(uint32_t); word++)
		{
			if(words[word] != 0xFFFFFFFFu)
			{
				erased = false;
				break;
			}
		}
		if(erased)
		{
			free_address = address;
			break;
		}
	}

	sequence = resistance_journal_next_sequence + 1u;
	if(sequence == 0)
	{
		sequence = 1u;
	}

	if(free_address == 0)
	{
		uint8_t first_to_keep =
			latest_count == CELL_RESISTANCE_JOURNAL_MAX_ENTRIES ? 1u : 0u;
		uint8_t i;
		if(!Flash_Erase(FLASH_RESISTANCE_JOURNAL_START_ADDRESS,
				FLASH_RESISTANCE_JOURNAL_END_ADDRESS))
		{
			return false;
		}
		free_address = FLASH_RESISTANCE_JOURNAL_START_ADDRESS;
		for(i = first_to_keep; i < latest_count; i++)
		{
			if(!Flash_Resistance_Write_Record(free_address, &latest[i],
					resistance_journal_next_sequence -
					(latest_count - 1u - i)))
			{
				return false;
			}
			free_address += sizeof(flash_resistance_record_t);
		}
	}
	if(!Flash_Resistance_Write_Record(free_address, entry, sequence))
	{
		return false;
	}
	resistance_journal_next_sequence = sequence;
	return true;
}

bool Flash_Write_Storage(void)
{
	if(sizeof(storage_data) > FLASH_PAGE_SIZE)
	{
		return false;
	}
	storage.controller_id = storage.config.controller_id;
	storage.can_baud_rate = storage.config.can_baud_rate;
	storage.conf_flash_write_cnt++;
	// writing back from uint8 to float applies the rounding so the user gets visual feedback in the UI
	storage.config.short_circuit_detection_voltage = (uint8_t)storage.config.short_circuit_detection_voltage;
	storage.config.short_circuit_detection_time = (uint8_t)storage.config.short_circuit_detection_time;
	return (
		Flash_Erase_Storage() &&
		Flash_Write(FLASH_STORAGE_START_ADDRESS, (uint32_t*)&storage, sizeof(storage_data))
	);
}

void Flash_Load_Storage(void)
{
	memcpy((void*)&storage, (uint8_t*)FLASH_STORAGE_START_ADDRESS, sizeof(storage_data));
}

bool Flash_Verify_New_Firmware_Image_Hardware_Identifier(uint32_t offset, uint8_t *data, uint32_t len)
{
	return offset == 0 && strcmp((char *)(data + HW_IDENTIFIER_OFFSET + 6), (char *)HW_IDENTIFIER_ADDRESS) == 0;
}

bool Flash_Verify_New_Firmware_Hardware_Identifier(void)
{
	return strcmp((char *)(FLASH_NEW_FIRMWARE_START_ADDRESS + HW_IDENTIFIER_OFFSET + 6), (char *)HW_IDENTIFIER_ADDRESS) == 0;
}

bool Flash_Verify_New_Firmware(void)
{
	uint8_t *pdata = (uint8_t*)FLASH_NEW_FIRMWARE_START_ADDRESS;
	int32_t ind = 0;
	uint32_t firmware_size = buffer_get_uint32(pdata, &ind);
	uint16_t firmware_crc = buffer_get_uint16(pdata, &ind);
	
	return (
		firmware_size != 0 &&
		firmware_size <= FLASH_MAIN_FIRMWARE_END_ADDRESS - FLASH_MAIN_FIRMWARE_START_ADDRESS &&
		Flash_Verify_New_Firmware_Hardware_Identifier() &&
		crc16(pdata + ind, firmware_size) == firmware_crc
	);
}

bool Flash_Erase_New_Firmware(uint32_t size)
{
	if (FLASH_NEW_FIRMWARE_END_ADDRESS - FLASH_NEW_FIRMWARE_START_ADDRESS < size)
	{
		return false;
	}
	return Flash_Erase(FLASH_NEW_FIRMWARE_START_ADDRESS, FLASH_NEW_FIRMWARE_START_ADDRESS + size);
}

bool Flash_Write_New_Firmware(uint32_t offset, uint8_t *data, uint32_t len)
{
	if(offset >= VESC_TOOL_BOOTLOADER_OFFSET)
	{
		// not compatible with VESC BMS bootloader
		return false;
	}
	if(offset == 0 && !Flash_Verify_New_Firmware_Image_Hardware_Identifier(offset, data, len))
	{
		return false;
	}
	return Flash_Write(FLASH_NEW_FIRMWARE_START_ADDRESS + offset, (uint32_t*)data, len);
}

bool Flash_Verify_Main_Firmware(void)
{
	uint8_t *pdata = (uint8_t*)FLASH_NEW_FIRMWARE_START_ADDRESS;
	int32_t ind = 0;
	uint32_t firmware_size = buffer_get_uint32(pdata, &ind);
	uint16_t firmware_crc = buffer_get_uint16(pdata, &ind);
	
	return (
		firmware_size != 0 &&
		firmware_size <= FLASH_MAIN_FIRMWARE_END_ADDRESS - FLASH_MAIN_FIRMWARE_START_ADDRESS &&
		crc16((uint8_t*)FLASH_MAIN_FIRMWARE_START_ADDRESS, firmware_size) == firmware_crc
	);
}

bool Flash_Copy_New_Firmware_To_Main_Firmware(void)
{
	uint8_t *pdata = (uint8_t*)FLASH_NEW_FIRMWARE_START_ADDRESS;
	int32_t ind = 0;
	uint32_t firmware_size = buffer_get_uint32(pdata, &ind);
	uint16_t firmware_crc = buffer_get_uint16(pdata, &ind);

	// pad to multiple of 4 bytes
	while ((firmware_size % 4) != 0)
	{
		firmware_size++;
	}
	return (
		Flash_Erase(FLASH_MAIN_FIRMWARE_START_ADDRESS, FLASH_MAIN_FIRMWARE_START_ADDRESS + firmware_size) &&
		Flash_Write(FLASH_MAIN_FIRMWARE_START_ADDRESS, (uint32_t*)(pdata + ind), firmware_size)
	);
}

bool Flash_Verify_Bootloader_Image_Hardware_Identifier(uint32_t offset, uint8_t *data, uint32_t len)
{
	return offset == 0 && strcmp((char *)(data + HW_IDENTIFIER_OFFSET), (char *)HW_IDENTIFIER_ADDRESS) == 0;
}

bool Flash_Verify_Bootloader_Hardware_Identifier(void)
{
	return strcmp((char *)(FLASH_BOOTLOADER_START_ADDRESS + HW_IDENTIFIER_OFFSET), (char *)HW_IDENTIFIER_ADDRESS) == 0;
}

bool Flash_Erase_Bootloader(void)
{
	return Flash_Erase(FLASH_BOOTLOADER_START_ADDRESS, FLASH_BOOTLOADER_END_ADDRESS);
}

bool Flash_Write_Bootloader(uint32_t offset, uint8_t *data, uint32_t len)
{
	if(offset >= VESC_TOOL_BOOTLOADER_OFFSET)
	{
		// this should never happen
		return false;
	}
	if(offset == 0 && !Flash_Verify_Bootloader_Image_Hardware_Identifier(offset, data, len))
	{
		return false;
	}
	return Flash_Write(FLASH_BOOTLOADER_START_ADDRESS + offset, (uint32_t*)data, len);
}

void Flash_Enter_Bootloader(void)
{
	if(!Flash_Verify_Bootloader_Hardware_Identifier())
	{
		return;
	}
	bootloader_trigger = BOOTLOADER_INIT_MAGIC_WORD;
	Flag.Power = 3;
}

void Flash_Exit_Bootloader(void)
{
	bootloader_trigger = BOOTLOADER_DONE_MAGIC_WORD;
	NVIC_SystemReset();
}

void Flash_Maybe_Jump_To_Bootloader(void)
{
	if(bootloader_trigger != BOOTLOADER_INIT_MAGIC_WORD)
	{
		return;
	}
	// clear magic word
	bootloader_trigger = 0;

	const volatile uint32_t* bootloader_data = (volatile uint32_t*)FLASH_BOOTLOADER_START_ADDRESS;
	uint32_t stack_pointer = bootloader_data[0];
	void (*bootloader_entry_point)(void) = (void (*)(void))(bootloader_data[1]);
	// clear interrupts
	for(int i = 0;i < 8U;i++) {
		NVIC->ICER[i] = 0xFFFFFFFF;
		NVIC->ICPR[i] = 0xFFFFFFFF;
	}
	// jump to bootloader
	__set_MSP(stack_pointer);
	bootloader_entry_point();
}

bool Flash_Did_Return_From_Bootloader(void)
{
	if(bootloader_trigger != BOOTLOADER_DONE_MAGIC_WORD)
	{
		return false;
	}

	bootloader_trigger = 0;
	return true;
}

void Flash_Set_Reboot_Request(void)
{
	bootloader_trigger = BMS_REBOOT_MAGIC_WORD;
}

bool Flash_Did_Request_Reboot(void)
{
	if(bootloader_trigger != BMS_REBOOT_MAGIC_WORD)
	{
		return false;
	}

	bootloader_trigger = 0;
	return true;
}
