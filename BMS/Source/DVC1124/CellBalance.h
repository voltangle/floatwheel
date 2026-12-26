#ifndef CELLBALANCE_H__
#define CELLBALANCE_H__

#include "DVC11XX.h"
#include "Voltage.h"
#include "Temperature.h"

extern u32 newBals;
extern uint8_t balance_override[AFE_MAX_CELL_CNT];


float DVC11XX_Calc_ChipTemp(void);
bool Balance_Contrl(u32 value);
void Balance_Temperature_Task(bool fresh);
bool Balance_Temperature_Blocked(void);
bool Balance_Stop_Pending(void);
void BalanceProcess(void);
void Balance_Stop(void);
void CalcuVolMaxMin(void);

#endif

