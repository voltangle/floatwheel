#ifndef __POWER_APP_H
#define __POWER_APP_H

#include <stdbool.h>
#include "mos.h"
#include "flag.h"
#include "pwr.h"
#include "ldo.h"
#include "led.h"
#include "key.h"
#include "Sleep.h"
#include "charger.h"
#include "User_Delay_Config.h"
 
void Power_Task(void);
void Power_Load_Permissions(void);
void Power_Set_Permissions(bool charge, bool balance);
void Power_Request_Reboot(void);
bool Power_Reboot_Requested(void);
bool Power_Permissions_Saved(void);
bool Power_Balance_Allowed(void);
void Charger_Stop(void);
void Charger_Task(void);
void Power_On_Detection(void);
void Automatic_Shutdown(void);

#endif

