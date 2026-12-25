#ifndef COULOMB_COUNTER_H
#define COULOMB_COUNTER_H

#include <stdbool.h>
#include <stdint.h>

void BMS_Counter_Init(void);
void BMS_Counter_Update(float current_a, float voltage_v, uint64_t time_ms);
void BMS_Counter_Save(void);
void BMS_Counter_Reset(bool reset_ah, bool reset_wh);

#endif
