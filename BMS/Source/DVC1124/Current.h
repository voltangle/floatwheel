#ifndef CURRENT_H__
#define CURRENT_H__
#include <stdbool.h>
#include "DVC11XX.h"
//------------------------------------------------------------------------------
float DVC11XX_Calc_CurrentWithCC1(float senseResistance_mR);
float DVC11XX_Calc_CurrentWithCC2(float senseResistance_mR);
float DVC11XX_Apply_Current_Zero_Offset(float current_a);
bool DVC11XX_Current_Zero_Calibration_Is_Done(void);
void DVC11XX_Current_Zero_Calibration_Reset(void);
void DVC11XX_Current_Zero_Calibration_Add_Sample(float current_a);
//------------------------------------------------------------------------------
#endif
