#include "vesc_can.h"
#include "datatypes.h"
#include "buffer.h"
#include "confparser.h"
#include "flash.h"
#include "mos.h"
#include "can.h"
#include "n32l40x_can.h"
#include "DVC1124_init.h"
#include "DVC1124_app.h"
#include "BMS_Protection.h"
#include "coulomb_counter.h"
#include "cell_resistance.h"
#include "power_app.h"

extern const uint8_t _binary_bms_config_bin_start[];
extern const uint8_t _binary_bms_config_bin_end[];

CAN_BMS_V_TOT 	BMS_V_TOT = 
{
	.Total_Voltage = 0,				//总电压
	.Charge_Input_Voltage = 0,		//充电器电压
};

CAN_BMS_I		BMS_I = 
{
	.Input_Current = 0,				//输入电流
	.Input_Current_BMS_IC = 0,		//BMS_IC电流
};


CAN_BMS_AH_WH	BMS_AH_WH = 
{
	.Ah_Counter = 0,				//电池毫安时
	.Wh_Counter = 0,				//电池W时 
};

CAN_BMS_V_CELL	BMS_V_CELL;

CAN_BMS_BAL		BMS_BAL = 
{
	.BMS_BAT.i = 0,					//单节电池状态
};

CAN_BMS_TEMPS	BMS_TEMPS;

CAN_BMS_HUM		BMS_HUM = 
{
	.Humidity = 0,					//湿度	0-10000(0%-100%);
	.Temp_Hum_Sensor = 0,			//温度	-10000-10000(-100°-100°)
	.Temp_IC = 0,					//IC温度
	.Pressure = 0,
};

#define BMS_DATA_VERSION 1u

CAN_BMS_SOC_SOH_TEMP_STAT	BMS_SOC_SOH_TEMP_STAT =
{
	.V_Cell_Min = 0,				//单节电池最低电压 扩大1000倍发送
	.V_Cell_Max = 0,				//单节电池最高电压 扩大1000倍发送
	.Soc = 0,						//0-255(0%-100%)
	.Soh = 0,						//0-255(0%-100%)
	.T_Cell_Max = 0,				//单节电池最大温度
	.Stat.bits = {
		.Is_Charge_Allowed = 1,
		.Is_Charge_OK = 0, // Wait for a voltage scan and protection checks.
	},
};

CAN_BMS_AH_WH_CHG_TOTAL		BMS_AH_WH_CHG_TOTAL =
{
	.Ah_Charge_Total = 0,			//安时
	.Wh_Charge_Total = 0,			//瓦时
};

CAN_BMS_AH_WH_DIS_TOTAL		BMS_AH_WH_DIS_TOTAL =
{
	.Ah_Discharge_Total = 0,		//安时
	.Wh_Discharge_Total = 0,		//瓦时
};	

VESC_CAN_TYPE VESC_CAN_DATA = 
{
	.pBMS_V_TOT 	= &BMS_V_TOT,
	.pBMS_I 		= &BMS_I,
	.pBMS_AH_WH		= &BMS_AH_WH,
	.pBMS_V_CELL	= &BMS_V_CELL,
	.pBMS_BAL		= &BMS_BAL,
	.pBMS_TEMPS     = &BMS_TEMPS,
	.pBMS_HUM		= &BMS_HUM,
	.pBMS_SOC_SOH_TEMP_STAT	= &BMS_SOC_SOH_TEMP_STAT,
	.pBMS_AH_WH_CHG_TOTAL 	= &BMS_AH_WH_CHG_TOTAL,
	.pBMS_AH_WH_DIS_TOTAL	= &BMS_AH_WH_DIS_TOTAL,
};

const char* BMS_Convert_Fault_To_Name(bms_fault_code fault)
{
	switch(fault)
	{
		case BMS_FAULT_CODE_NONE:
			return "No fault";
		break;

		case BMS_FAULT_CODE_OVERVOLTAGE:
			return "High Voltage";
		break;

		case BMS_FAULT_CODE_UNDERVOLTAGE:
			return "Low Voltage";
		break;

		case BMS_FAULT_CODE_DISCHARGE_OVERCURRENT:
			return "High Charge Current";
		break;

		case BMS_FAULT_CODE_CHARGE_OVERCURRENT:
			return "Low Charge Current";
		break;

		case BMS_FAULT_CODE_SHORT_CIRCUIT:
			return "Short-Circuit";
		break;

		case BMS_FAULT_CODE_OVERTEMPERATURE:
			return "High Temperature";
		break;

		case BMS_FAULT_CODE_LOWTEMPERATURE:
			return "Low Temperature";
		break;

		default:
			return "Unknown fault";
		break;
	}
}

static const char* BMS_Get_Status_String(void)
{
	const BMS_STAT *stat = &VESC_CAN_DATA.pBMS_SOC_SOH_TEMP_STAT->Stat;

	if(Flag.Short_Circuit)
	{
		return "FAULT: Short-Circuit";
	}
	if(Flag.Overvoltage)
	{
		return "FAULT: High Voltage";
	}
	if(Flag.Undervoltage)
	{
		return "FAULT: Low Voltage";
	}
	if(Flag.Electric_Discharge_Overcurrent)
	{
		return "FAULT: Discharge Overcurrent";
	}
	if(Flag.Charging_Overcurrent)
	{
		return "FAULT: Charge Overcurrent";
	}
	if(Flag.Overtemperature)
	{
		return "FAULT: High Temperature";
	}
	if(Flag.Lowtemperature)
	{
		return "FAULT: Low Temperature";
	}

	if(Balance_Stop_Pending())
	{
		return "FAULT: Balance stop unconfirmed";
	}
	if(!Power_Permissions_Saved())
	{
		return "FAULT: Permissions not saved";
	}
	if(Power_Balance_Allowed() && Balance_Temperature_Blocked())
	{
		return Flag.Charge_Allowed ? "Balancing paused: IC temperature" :
			"Charging off; balance paused: IC temp";
	}
	if(!Flag.Charge_Allowed)
	{
		if(!Power_Balance_Allowed())
		{
			return "Charging and balancing disabled";
		}
		return stat->bits.Is_Balancing ? "Charging disabled; balancing" : "Charging disabled";
	}
	if(!Power_Balance_Allowed())
	{
		return stat->bits.Is_Charging ? "Charging; balancing disabled" : "Balancing disabled";
	}
	if(stat->bits.Is_Charging && stat->bits.Is_Balancing)
	{
		return "Charging + balancing";
	}
	if(stat->bits.Is_Charging)
	{
		return "Charging";
	}
	if(stat->bits.Is_Balancing)
	{
		return "Balancing";
	}
	if(DVC_1124.Current_CC2 > 0.3f)
	{
		return "Discharging";
	}
	if(CHARGER == 1)
	{
		return "Charge inhibited";
	}
	return Flag.Power == 2 ? "Idle" : "Off";
}

CanTxMessage CAN_TX_Config;
can_queued_message can_tx_queue[CAN_TX_QUEUE_SIZE];
int can_tx_queue_head = 0;
int can_tx_queue_size = 0;
int can_tx_queue_size_max = 0;

void VESC_CAN_Reinit(void)
{
	/*
	 * Reconfigure the peripheral and discard queued messages from before
	 * balancing-only shutdown. The status task will publish fresh values.
	 */
	CANM_Init();
	CAN_Config();
	can_tx_queue_head = 0;
	can_tx_queue_size = 0;
}

bool VESC_CAN_Is_Moving(void)
{
	int32_t erpm = VESC_CAN_RX_DATA.pSTATUS->Rpm;
	return erpm >= VESC_CAN_MOVING_ERPM_THRESHOLD ||
		erpm <= -VESC_CAN_MOVING_ERPM_THRESHOLD;
}

void VESC_CAN_Transmit_Task(void)
{
	int i, j;
	can_queued_message* message;

	// fill all mailboxes
	for(i = 0; i < 3; i++)
	{
		// check if there is a new message to transmit
		if(can_tx_queue_size == 0)
		{
			return;
		}

		message = can_tx_queue + can_tx_queue_head;
		CAN_TX_Config.StdId = 0;
		CAN_TX_Config.ExtId = (uint32_t)(message->can_id|(message->can_packet_id<<8));
		CAN_TX_Config.IDE = CAN_ID_EXT;
		CAN_TX_Config.RTR = CAN_RTRQ_DATA;
		CAN_TX_Config.DLC = message->len;
		memcpy(CAN_TX_Config.Data,message->data,message->len);

		if(CAN_TransmitMessage(CAN,&CAN_TX_Config) == CAN_TxSTS_NoMailBox)
		{
			return;
		}

		can_tx_queue_head = (can_tx_queue_head + 1) % CAN_TX_QUEUE_SIZE;
		can_tx_queue_size--;
	}
}

uint8_t can_tx_buffer[8];

void VESC_COMM_CAN_Transmit(uint8_t can_id,CAN_PACKET_ID can_packet_id,uint8_t *buffer,unsigned int len)
{
	int i;
	uint32_t eid = (can_id|(can_packet_id<<8));
	can_queued_message *message = can_tx_queue + (can_tx_queue_head + can_tx_queue_size) % CAN_TX_QUEUE_SIZE;

	if(can_tx_queue_size == CAN_TX_QUEUE_SIZE || len > 8)
	{
		return;
	}

	message->can_id = can_id;
	message->can_packet_id = can_packet_id;
	message->len = len;
	memcpy(message->data,buffer,len);

	can_tx_queue_size++;
	if(can_tx_queue_size > can_tx_queue_size_max)
	{
		can_tx_queue_size_max = can_tx_queue_size;
	}
}

void VESC_COMM_CAN_Transmit_Buffer(uint8_t can_id,uint8_t *pdata,unsigned int len,uint8_t send)
{
	int32_t ind;
	unsigned int i;
	unsigned int end_i = 0;
	uint16_t crc;

	if(len<=6)
	{
		can_tx_buffer[0] = storage.config.controller_id;
		can_tx_buffer[1] = send;
		ind = 2;
		memcpy(can_tx_buffer+ind,pdata,len);
		ind += len;

		VESC_COMM_CAN_Transmit(can_id,CAN_PACKET_PROCESS_SHORT_BUFFER,can_tx_buffer,ind);
	}
	else
	{
		for (i=0;i<len;i+=7)
		{
			if (i > 255)
			{
				break;
			}
			end_i = i+7;

			can_tx_buffer[0] = i;
			if ((i+7) <= len)
			{
				memcpy(can_tx_buffer+1,pdata+i,7);
				ind = 8;
			}
			else
			{
				memcpy(can_tx_buffer+1,pdata+i,len-i);
				ind = len-i+1;
			}

			VESC_COMM_CAN_Transmit(can_id,CAN_PACKET_FILL_RX_BUFFER,can_tx_buffer,ind);
		}

		for (i = end_i;i<len;i += 6)
		{
			ind = 0;
			buffer_append_uint16(can_tx_buffer, i, &ind);
			if ((i+6) <= len)
			{
				memcpy(can_tx_buffer+ind,pdata+i,6);
				ind = 8;
			}
			else
			{
				memcpy(can_tx_buffer+ind,pdata+i,len-i);
				ind += len-i;
			}

			VESC_COMM_CAN_Transmit(can_id,CAN_PACKET_FILL_RX_BUFFER_LONG,can_tx_buffer,ind);
		}

		ind = 0;
		can_tx_buffer[ind++] = storage.config.controller_id;
		can_tx_buffer[ind++] = send;
		buffer_append_uint16(can_tx_buffer, len, &ind);
		crc = crc16(pdata, len);
		buffer_append_uint16(can_tx_buffer, crc, &ind);

		VESC_COMM_CAN_Transmit(can_id,CAN_PACKET_PROCESS_RX_BUFFER,can_tx_buffer,6);
	}
}

void VESC_Send_Notify_Boot(void)
{
	VESC_COMM_CAN_Transmit(
		storage.config.controller_id,
		CAN_PACKET_NOTIFY_BOOT,
		(uint8_t *)HW_NAME,
		(strlen(HW_NAME) < 8) ? strlen(HW_NAME) : 8);
}

/**************************************************
 * @brie  :VESC_Set_BMS_V_TOT()
 * @note  :设置总电压 	充电器电压
 * @param :vesc_can_data	VESC_CAN_TYPE
 * @retval:无
 **************************************************/
void VESC_Set_BMS_V_TOT(VESC_CAN_TYPE *vesc_can_data)
{
	int32_t ind = 0;
	
	buffer_append_float32_auto(can_tx_buffer, vesc_can_data->pBMS_V_TOT->Total_Voltage.f, &ind);
	buffer_append_float32_auto(can_tx_buffer, vesc_can_data->pBMS_V_TOT->Charge_Input_Voltage.f, &ind);

	VESC_COMM_CAN_Transmit(0xFF,CAN_PACKET_BMS_V_TOT,can_tx_buffer,ind);
}

/**************************************************
 * @brie  :VESC_Set_BMS_I()
 * @note  :设置输入电流 	BMS_IC电流
 * @param :vesc_can_data	VESC_CAN_TYPE
 * @retval:无
 **************************************************/
void VESC_Set_BMS_I(VESC_CAN_TYPE *vesc_can_data)
{
	int32_t ind = 0;
	
	buffer_append_float32_auto(can_tx_buffer, vesc_can_data->pBMS_I->Input_Current.f, &ind);
	buffer_append_float32_auto(can_tx_buffer, vesc_can_data->pBMS_I->Input_Current_BMS_IC.f, &ind);

	VESC_COMM_CAN_Transmit(0xFF,CAN_PACKET_BMS_I,can_tx_buffer,ind);
}

/**************************************************
 * @brie  :VESC_Set_BMS_AH_WH()
 * @note  :设置电池毫安时 	电池W时 
 * @param :vesc_can_data	VESC_CAN_TYPE
 * @retval:无
 **************************************************/
void VESC_Set_BMS_AH_WH(VESC_CAN_TYPE *vesc_can_data)
{
	int32_t ind = 0;
	
	buffer_append_float32_auto(can_tx_buffer, vesc_can_data->pBMS_AH_WH->Ah_Counter.f, &ind);
	buffer_append_float32_auto(can_tx_buffer, vesc_can_data->pBMS_AH_WH->Wh_Counter.f, &ind);

	VESC_COMM_CAN_Transmit(0xFF,CAN_PACKET_BMS_AH_WH,can_tx_buffer,ind);
}

/**************************************************
 * @brie  :VESC_Set_BMS_V_CELL()
 * @note  :设置单节电池电压 
 * @param :vesc_can_data	VESC_CAN_TYPE
 * @retval:无
 **************************************************/
void VESC_Set_BMS_V_CELL(VESC_CAN_TYPE *vesc_can_data,uint8_t start_cell_id)
{
	int32_t ind = 0;

	can_tx_buffer[ind++] = start_cell_id;
	can_tx_buffer[ind++] = storage.config.cell_num;
	if(start_cell_id < storage.config.cell_num)
	{
		buffer_append_int16(can_tx_buffer, vesc_can_data->pBMS_V_CELL->BMS_Single_Voltage[start_cell_id], &ind);
	}
	if(start_cell_id+1 < storage.config.cell_num)
	{
		buffer_append_int16(can_tx_buffer, vesc_can_data->pBMS_V_CELL->BMS_Single_Voltage[start_cell_id+1], &ind);
	}
	if(start_cell_id+2 < storage.config.cell_num)
	{
		buffer_append_int16(can_tx_buffer, vesc_can_data->pBMS_V_CELL->BMS_Single_Voltage[start_cell_id+2], &ind);
	}
	
	VESC_COMM_CAN_Transmit(0xFF,CAN_PACKET_BMS_V_CELL,can_tx_buffer,ind);
}

/**************************************************
 * @brie  :VESC_Set_BMS_BAL()
 * @note  :设置单节电池状态 
 * @param :vesc_can_data	VESC_CAN_TYPE
 * @retval:无
 **************************************************/
void VESC_Set_BMS_BAL(VESC_CAN_TYPE *vesc_can_data)
{
	int32_t ind = 0;

	can_tx_buffer[ind++] = storage.config.cell_num;
	can_tx_buffer[ind++] = 0;
	can_tx_buffer[ind++] = 0;
	can_tx_buffer[ind++] = 0;
	buffer_append_uint32(can_tx_buffer, vesc_can_data->pBMS_BAL->BMS_BAT.i, &ind);

	VESC_COMM_CAN_Transmit(0xFF,CAN_PACKET_BMS_BAL,can_tx_buffer,ind);
}

/**************************************************
 * @brie  :VESC_Set_BMS_TEMPS()
 * @note  :设置温度 
 * @param :vesc_can_data	VESC_CAN_TYPE
 * @retval:无
 **************************************************/
void VESC_Set_BMS_TEMPS(VESC_CAN_TYPE *vesc_can_data,uint8_t start_sensor_id)
{
	int32_t ind = 0;
	
	can_tx_buffer[ind++] = start_sensor_id;
	can_tx_buffer[ind++] = MAX_TEMP_SENSORS;
	if(start_sensor_id < MAX_TEMP_SENSORS)
	{
		buffer_append_int16(can_tx_buffer, vesc_can_data->pBMS_TEMPS->BMS_Single_Temp[start_sensor_id], &ind);
	}
	if(start_sensor_id+1 < MAX_TEMP_SENSORS)
	{
		buffer_append_int16(can_tx_buffer, vesc_can_data->pBMS_TEMPS->BMS_Single_Temp[start_sensor_id+1], &ind);
	}
	if(start_sensor_id+2 < MAX_TEMP_SENSORS)
	{
		buffer_append_int16(can_tx_buffer, vesc_can_data->pBMS_TEMPS->BMS_Single_Temp[start_sensor_id+2], &ind);
	}
	
	VESC_COMM_CAN_Transmit(0xFF,CAN_PACKET_BMS_TEMPS,can_tx_buffer,ind);
}

/**************************************************
 * @brie  :VESC_Set_BMS_HUM()
 * @note  :设置湿度 温度 IC温度  
 * @param :vesc_can_data	VESC_CAN_TYPE
 * @retval:无
 **************************************************/
void VESC_Set_BMS_HUM(VESC_CAN_TYPE *vesc_can_data)
{
	int32_t ind = 0;
	
	buffer_append_int16(can_tx_buffer, vesc_can_data->pBMS_HUM->Temp_Hum_Sensor, &ind);
	buffer_append_int16(can_tx_buffer, vesc_can_data->pBMS_HUM->Humidity, &ind);
	buffer_append_int16(can_tx_buffer, vesc_can_data->pBMS_HUM->Temp_IC, &ind);
	buffer_append_int16(can_tx_buffer, vesc_can_data->pBMS_HUM->Pressure, &ind);

	VESC_COMM_CAN_Transmit(0xFF,CAN_PACKET_BMS_HUM,can_tx_buffer,ind);
}

/**************************************************
 * @brie  :VESC_Set_BMS_SOC_SOH_TEMP_STAT()
 * @note  :设置单节电池最低电压
 *			   单节电池最高电压
 *			    Soc
 *				Soh
 *			   单节电池最大温度
 *			   状态
 * @param :vesc_can_data	VESC_CAN_TYPE
 * @retval:无
 **************************************************/
void VESC_Set_BMS_SOC_SOH_TEMP_STAT(VESC_CAN_TYPE *vesc_can_data)
{
	int32_t ind = 0;
	
	buffer_append_int16(can_tx_buffer, vesc_can_data->pBMS_SOC_SOH_TEMP_STAT->V_Cell_Min, &ind);
	buffer_append_int16(can_tx_buffer, vesc_can_data->pBMS_SOC_SOH_TEMP_STAT->V_Cell_Max, &ind);
	can_tx_buffer[ind++] =  (uint8_t)(vesc_can_data->pBMS_SOC_SOH_TEMP_STAT->Soc * 255);
	can_tx_buffer[ind++] =  (uint8_t)(vesc_can_data->pBMS_SOC_SOH_TEMP_STAT->Soh * 255);
	can_tx_buffer[ind++] =  (uint8_t)(roundf(vesc_can_data->pBMS_SOC_SOH_TEMP_STAT->T_Cell_Max));
	// The controller uses the high nibble to select the temperature labels.
	can_tx_buffer[ind++] = (vesc_can_data->pBMS_SOC_SOH_TEMP_STAT->Stat.i & 0x0F) |
		(BMS_DATA_VERSION << 4);

	VESC_COMM_CAN_Transmit(0xFF,CAN_PACKET_BMS_SOC_SOH_TEMP_STAT,can_tx_buffer,ind);
}

/**************************************************
 * @brie  :VESC_Set_BMS_AH_WH_CHG_TOTAL()
 * @note  :设置充电安时 	充电瓦时
 * @param :vesc_can_data	VESC_CAN_TYPE
 * @retval:无
 **************************************************/
void VESC_Set_BMS_AH_WH_CHG_TOTAL(VESC_CAN_TYPE *vesc_can_data)
{
	int32_t ind = 0;
	
	buffer_append_float32_auto(can_tx_buffer, vesc_can_data->pBMS_AH_WH_CHG_TOTAL->Ah_Charge_Total.f, &ind);
	buffer_append_float32_auto(can_tx_buffer, vesc_can_data->pBMS_AH_WH_CHG_TOTAL->Wh_Charge_Total.f, &ind);

	VESC_COMM_CAN_Transmit(0xFF,CAN_PACKET_BMS_AH_WH_CHG_TOTAL,can_tx_buffer,ind);
}

/**************************************************
 * @brie  :VESC_Set_BMS_AH_WH_DIS_TOTAL()
 * @note  :设置安时 瓦时
 * @param :vesc_can_data	VESC_CAN_TYPE
 * @retval:无
 **************************************************/
void VESC_Set_BMS_AH_WH_DIS_TOTAL(VESC_CAN_TYPE *vesc_can_data)
{
	int32_t ind = 0;
	
	buffer_append_float32_auto(can_tx_buffer, vesc_can_data->pBMS_AH_WH_DIS_TOTAL->Ah_Discharge_Total.f, &ind);
	buffer_append_float32_auto(can_tx_buffer, vesc_can_data->pBMS_AH_WH_DIS_TOTAL->Wh_Discharge_Total.f, &ind);

	VESC_COMM_CAN_Transmit(0xFF,CAN_PACKET_BMS_AH_WH_DIS_TOTAL,can_tx_buffer,ind);
}

void VESC_Send_BMS_Status_Text(void)
{
	// The receiver overwrites eight bytes per frame, even for shorter statuses.
	uint8_t text[40] = {0};
	const char *status = BMS_Get_Status_String();
	size_t len = strlen(status);
	memcpy(text, status, len < sizeof(text) ? len : sizeof(text) - 1);

	for(int i = 0; i < 5; i++)
	{
		VESC_COMM_CAN_Transmit(0xFF, CAN_PACKET_BMS_STATUS_1 + i, text + 8*i, 8);
	}
}

void VESC_Send_Pong(uint8_t can_id)
{
	can_tx_buffer[0] = storage.config.controller_id;
	can_tx_buffer[1] = HW_TYPE_VESC_BMS;

	VESC_COMM_CAN_Transmit(can_id,CAN_PACKET_PONG,can_tx_buffer,2);
}

#define PRINTF_BUFFER_SIZE 600

void VESC_Printf(uint8_t can_id,const char *fmt,...)
{
	va_list arg;
	va_start(arg,fmt);
	int len;
	uint8_t buffer[PRINTF_BUFFER_SIZE];

	buffer[0] = COMM_PRINT;
	len = vsnprintf((char*)(buffer+1),PRINTF_BUFFER_SIZE-1,fmt,arg)+1;
	va_end(arg);

	if(len>=PRINTF_BUFFER_SIZE)
	{
		len = PRINTF_BUFFER_SIZE;
	}

	if (can_id != 0)
	{
		VESC_COMM_CAN_Transmit_Buffer(can_id,buffer,len,1);
	}
}

CAN_STATUS STATUS =
{
	.Rpm = 0,			//转速
	.Duty_Cycle = 0,	//占空比
	.Total_Current = 0,	//总电流
};

CAN_STATUS_2 STATUS_2 = 
{
	.Amp_Hours_Charged = 0,	//充电的安时
	.Amp_Hours = 0,			//消耗的安时
};

CAN_STATUS_3 STATUS_3 = 
{
	.Watt_Hours_Charged = 0,	//充电的瓦时
	.Watt_Hours = 0,			//消耗的瓦时
};

CAN_STATUS_4 STATUS_4 = 
{
	.PID_Pos = 0,				//不清楚数据类型
	.Total_Input_Current = 0,	//输入总电流
	.Motor_Temp = 0,			//电机温度
	.MOSFET_Temp = 0,			//MOS管温度
};

CAN_STATUS_5 STATUS_5 = 
{
	.Input_Voltage = 0,		//输入电压
	.Tachometer_Value = 0,	//转速表?不确定
};

VESC_CAN_RX_TYPE VESC_CAN_RX_DATA = 
{
	.pSTATUS = &STATUS,
	.pSTATUS_2 = &STATUS_2,
	.pSTATUS_3 = &STATUS_3,
	.pSTATUS_4 = &STATUS_4,
	.pSTATUS_5 = &STATUS_5,
};

// Single producer (CAN IRQ) and single consumer (main loop). One spare
// slot distinguishes full from empty without a shared read-modify-write.
#define RX_SLOTS (CAN_RX_QUEUE_SIZE + 1u)
static can_queued_message can_rx_queue[RX_SLOTS];
static unsigned rx_read;
static unsigned rx_write;
static volatile unsigned rx_high_water;
static volatile uint32_t rx_drops;
static volatile uint32_t rx_overruns;
static uint32_t rx_crc_errors;

static unsigned rx_depth(unsigned read, unsigned write)
{
	return (write + RX_SLOTS - read) % RX_SLOTS;
}

void VESC_CAN_RX_Overrun(void)
{
	rx_overruns++;
}

void VESC_CAN_RX_Inte(CanRxMessage *can_rx_struct)
{
	uint8_t id = can_rx_struct->ExtId & 0xFF;
	uint32_t vesc_can_cmd = can_rx_struct->ExtId>>8;
	if(can_rx_struct->IDE != CAN_ID_EXT || can_rx_struct->RTR != CAN_RTRQ_DATA ||
		can_rx_struct->DLC > 8 || vesc_can_cmd > UINT8_MAX)
	{
		return;
	}

	if(id != 255 &&
		 id != storage.config.controller_id &&
		 vesc_can_cmd != CAN_PACKET_STATUS &&
		 vesc_can_cmd != CAN_PACKET_STATUS_2 &&
		 vesc_can_cmd != CAN_PACKET_STATUS_3 &&
		 vesc_can_cmd != CAN_PACKET_STATUS_4 &&
		 vesc_can_cmd != CAN_PACKET_STATUS_5)
	{
		return;
	}
	unsigned write = __atomic_load_n(&rx_write, __ATOMIC_RELAXED);
	unsigned next = (write + 1u) % RX_SLOTS;
	unsigned read = __atomic_load_n(&rx_read, __ATOMIC_ACQUIRE);
	if(next == read)
	{
		rx_drops++;
		return;
	}

	can_queued_message *message = &can_rx_queue[write];
	message->can_id = id;
	message->can_packet_id = vesc_can_cmd;
	message->len = can_rx_struct->DLC;
	memcpy(message->data, can_rx_struct->Data, can_rx_struct->DLC);

	__atomic_store_n(&rx_write, next, __ATOMIC_RELEASE);
	unsigned depth = rx_depth(read, next);
	if(depth > rx_high_water)
	{
		rx_high_water = depth;
	}
}

uint8_t rx_buffer[RX_BUFFER_SIZE];

void VESC_CAN_Receive_Task(void)
{
	unsigned read = __atomic_load_n(&rx_read, __ATOMIC_RELAXED);
	if(read == __atomic_load_n(&rx_write, __ATOMIC_ACQUIRE))
	{
		return;
	}

	// Copy before releasing the slot: processing can include a flash write.
	can_queued_message message = can_rx_queue[read];
	uint8_t id = message.can_id;
	uint8_t vesc_can_cmd = message.can_packet_id;
	uint8_t len = message.len;
	uint8_t *pdata = message.data;
	// Leave room for large command replies, but never block fragment
	// reassembly or controller status on a pending telemetry burst.
	if((vesc_can_cmd == CAN_PACKET_PROCESS_RX_BUFFER ||
		vesc_can_cmd == CAN_PACKET_PROCESS_SHORT_BUFFER) &&
		can_tx_queue_size > CAN_TX_QUEUE_SIZE - 128)
	{
		return;
	}
	__atomic_store_n(&rx_read, (read + 1u) % RX_SLOTS, __ATOMIC_RELEASE);
	
	int32_t ind = 0;
	uint16_t rx_buffer_len;
	uint16_t rx_buffer_ind;
	uint16_t crc;
	static uint8_t received_id = 0;
	uint8_t commands_send;

	if(id == 255 || id == storage.config.controller_id)
	{
		switch(vesc_can_cmd)
		{
			case CAN_PACKET_FILL_RX_BUFFER:
				if(len < 2) break;
				memcpy(rx_buffer+pdata[0],pdata+1,len-1);
			break;

			case CAN_PACKET_FILL_RX_BUFFER_LONG:
				if(len < 3) break;
				rx_buffer_ind = buffer_get_uint16(pdata, &ind);
				if(rx_buffer_ind + len - 2 <= RX_BUFFER_SIZE)
				{
					memcpy(rx_buffer+rx_buffer_ind,pdata+ind,len-2);
				}
			break;

			case CAN_PACKET_PROCESS_RX_BUFFER:
				if(len < 6) break;
				received_id = pdata[ind++];
				commands_send = pdata[ind++];

				rx_buffer_len = buffer_get_uint16(pdata, &ind);
				if(rx_buffer_len > RX_BUFFER_SIZE)
				{
					break;
				}

				crc = buffer_get_uint16(pdata, &ind);
				if(crc16(rx_buffer,rx_buffer_len) != crc)
				{
					rx_crc_errors++;
					break;
				}
				else
				{
					switch(commands_send)
					{
						case 0:
							VESC_Process_Command(rx_buffer,rx_buffer_len,received_id);
						break;

						case 1:
							VESC_COMM_CAN_Transmit_Buffer(received_id,rx_buffer,rx_buffer_len,1);
						break;

						case 2:
							received_id = 0;
							VESC_Process_Command(rx_buffer,rx_buffer_len,0);
						break;

						default:
						break;
					}
				}
			break;

			case CAN_PACKET_PROCESS_SHORT_BUFFER:
				if(len < 3) break;
				received_id = pdata[ind++];
				commands_send = pdata[ind++];

				switch(commands_send)
				{
					case 0:
						VESC_Process_Command(pdata+ind,len-ind,received_id);
					break;

					case 1:
						VESC_COMM_CAN_Transmit_Buffer(received_id,pdata+ind,len-ind,1);
					break;

					case 2:
						received_id = 0;
						VESC_Process_Command(pdata+ind,len-ind,0);
					break;

					default:
					break;
				}
			break;

			case CAN_PACKET_PING:
				VESC_Send_Pong(pdata[0]);
			break;

			case CAN_PACKET_SHUTDOWN:
				if(Flag.Power != 0 &&
					 Flag.Charger_ON == 0 &&
					 !VESC_CAN_Is_Moving())
				{
					Flag.Power = 3;
				}
			break;

			default:
			break;
		}
	}

	switch(vesc_can_cmd)
	{
		case CAN_PACKET_STATUS:
			VESC_CAN_RX_DATA.pSTATUS->Rpm = buffer_get_int32(pdata, &ind);
			VESC_CAN_RX_DATA.pSTATUS->Total_Current = (float)buffer_get_int16(pdata, &ind) / 10;
			VESC_CAN_RX_DATA.pSTATUS->Duty_Cycle = (float)buffer_get_int16(pdata, &ind) / 1000;
		break;
		
		case CAN_PACKET_STATUS_2:
			VESC_CAN_RX_DATA.pSTATUS_2->Amp_Hours = (float)buffer_get_int32(pdata, &ind) / 10000;
			VESC_CAN_RX_DATA.pSTATUS_2->Amp_Hours_Charged	= (float)buffer_get_int32(pdata, &ind) / 10000;
		break;
		
		case CAN_PACKET_STATUS_3:
			VESC_CAN_RX_DATA.pSTATUS_3->Watt_Hours = (float)buffer_get_int32(pdata, &ind) / 10000;
			VESC_CAN_RX_DATA.pSTATUS_3->Watt_Hours_Charged = (float)buffer_get_int32(pdata, &ind) / 10000;
		break;
		
		case CAN_PACKET_STATUS_4:
			VESC_CAN_RX_DATA.pSTATUS_4->MOSFET_Temp = (float)buffer_get_int16(pdata, &ind) / 10;
			VESC_CAN_RX_DATA.pSTATUS_4->Motor_Temp = (float)buffer_get_int16(pdata, &ind) / 10;
			VESC_CAN_RX_DATA.pSTATUS_4->Total_Input_Current = (float)buffer_get_int16(pdata, &ind) / 10;
			VESC_CAN_RX_DATA.pSTATUS_4->PID_Pos = (float)buffer_get_int16(pdata, &ind) / 50;
		break;
		
		case CAN_PACKET_STATUS_5:
			VESC_CAN_RX_DATA.pSTATUS_5->Tachometer_Value = buffer_get_int32(pdata, &ind);
			VESC_CAN_RX_DATA.pSTATUS_5->Input_Voltage = (float)buffer_get_int16(pdata, &ind) / 10;
		break;

		default:

		break;

	}

}

bool VESC_Check_Command_HW(uint8_t *pdata,int32_t *ind)
{
	HW_TYPE hw = pdata[(*ind)++];
	char *hw_name = (char*)(pdata + *ind);
	*ind += strlen(hw_name) + 1;
	return hw == HW_TYPE_VESC_BMS && strcmp(hw_name, HW_NAME) == 0;
}

void VESC_Process_Command(uint8_t *pdata,uint16_t len,uint8_t reply_to)
{
	int32_t ind = 0;
	uint8_t buffer[RX_BUFFER_SIZE];
	int i;
	main_config_t conf;
	main_config_t *conf_ptr = &conf;
	int conf_ind;
	int16_t value16;
	int32_t value32;
	bool baud_changed = false;
	bool DVC1124_config_changed = false;
	static bool flash_bootloader = false;
	static uint32_t flash_firmware_size = 0;
	static uint16_t flash_prev_trailing_bytes;
	bool flash_res;

	if(!len)
	{
		return;
	}

	COMM_PACKET_ID packet_id = pdata[0];
	pdata++;
	len--;

	switch(packet_id)
	{
		case COMM_FW_VERSION:
			buffer[ind++] = COMM_FW_VERSION;
			buffer[ind++] = VESC_FW_VERSION_MAJOR;
			buffer[ind++] = VESC_FW_VERSION_MINOR;
			strncpy((char*)(buffer+ind),HW_NAME,strlen(HW_NAME));
			ind += strlen(HW_NAME);
			buffer[ind++] = '\0';
			memcpy(buffer+ind,(uint8_t*)(UID_BASE),UID_LENGTH);
			ind += UID_LENGTH;
			buffer[ind++] = 0; // Is paired?
			buffer[ind++] = VESC_FW_TEST_VERSION_NUMBER;
			buffer[ind++] = HW_TYPE_VESC_BMS;
			buffer[ind++] = 1; // Custom configs
			if (reply_to != 0)
			{
				VESC_COMM_CAN_Transmit_Buffer(reply_to,buffer,ind,1);
			}
		break;

		case COMM_FW_INFO:
			buffer[ind++] = COMM_FW_INFO;
			buffer[ind++] = VESC_FW_VERSION_MAJOR;
			buffer[ind++] = VESC_FW_VERSION_MINOR;
			buffer[ind++] = VESC_FW_TEST_VERSION_NUMBER;
#ifdef GIT_COMMIT_SHA
			uint8_t sha_len = strlen(GIT_COMMIT_SHA) < 46 ? strlen(GIT_COMMIT_SHA) : 46;
			strncpy((char*)(buffer+ind),GIT_COMMIT_SHA,sha_len);
			ind += sha_len;
#endif
			buffer[ind++] = '\0';  // null terminate (possibly empty) GIT_COMMIT_SHA
			buffer[ind++] = '\0';  // empty string in place of USER_GIT_COMMIT_HASH
			if (reply_to != 0)
			{
				VESC_COMM_CAN_Transmit_Buffer(reply_to,buffer,ind,1);
			}
		break;

		case COMM_BMS_GET_VALUES:
			buffer[ind++] = COMM_BMS_GET_VALUES;
			buffer_append_float32(buffer, VESC_CAN_DATA.pBMS_V_TOT->Total_Voltage.f, 1000000, &ind);
			buffer_append_float32(buffer, VESC_CAN_DATA.pBMS_V_TOT->Charge_Input_Voltage.f, 1000000, &ind);
			buffer_append_float32(buffer, VESC_CAN_DATA.pBMS_I->Input_Current.f, 1000000, &ind);
			buffer_append_float32(buffer, VESC_CAN_DATA.pBMS_I->Input_Current_BMS_IC.f, 1000000, &ind);
			buffer_append_float32(buffer, VESC_CAN_DATA.pBMS_AH_WH->Ah_Counter.f, 1000, &ind);
			buffer_append_float32(buffer, VESC_CAN_DATA.pBMS_AH_WH->Wh_Counter.f, 1000, &ind);
			buffer[ind++] = storage.config.cell_num;
			for(i=0;i<storage.config.cell_num;i++)
			{
				buffer_append_int16(buffer, VESC_CAN_DATA.pBMS_V_CELL->BMS_Single_Voltage[i], &ind);
			}
			for(i=0;i<storage.config.cell_num;i++)
			{
				buffer[ind++] = (VESC_CAN_DATA.pBMS_BAL->BMS_BAT.i & (1 << i)) ? 1 : 0;
			}
			buffer[ind++] = MAX_TEMP_SENSORS;
			for(i=0;i<MAX_TEMP_SENSORS;i++)
			{
				buffer_append_int16(buffer, VESC_CAN_DATA.pBMS_TEMPS->BMS_Single_Temp[i], &ind);
			}
			buffer_append_int16(buffer, VESC_CAN_DATA.pBMS_HUM->Temp_IC, &ind);
			buffer_append_int16(buffer, VESC_CAN_DATA.pBMS_HUM->Temp_Hum_Sensor, &ind);
			buffer_append_int16(buffer, VESC_CAN_DATA.pBMS_HUM->Humidity, &ind);
			buffer_append_float16(buffer, VESC_CAN_DATA.pBMS_SOC_SOH_TEMP_STAT->T_Cell_Max, 100, &ind);
			buffer_append_float16(buffer, VESC_CAN_DATA.pBMS_SOC_SOH_TEMP_STAT->Soc, 1000, &ind);
			buffer_append_float16(buffer, VESC_CAN_DATA.pBMS_SOC_SOH_TEMP_STAT->Soh, 1000, &ind);
			buffer[ind++] = storage.config.controller_id;
			buffer_append_float32_auto(buffer, VESC_CAN_DATA.pBMS_AH_WH_CHG_TOTAL->Ah_Charge_Total.f, &ind);
			buffer_append_float32_auto(buffer, VESC_CAN_DATA.pBMS_AH_WH_CHG_TOTAL->Wh_Charge_Total.f, &ind);
			buffer_append_float32_auto(buffer, VESC_CAN_DATA.pBMS_AH_WH_DIS_TOTAL->Ah_Discharge_Total.f, &ind);
			buffer_append_float32_auto(buffer, VESC_CAN_DATA.pBMS_AH_WH_DIS_TOTAL->Wh_Discharge_Total.f, &ind);
			buffer_append_int16(buffer, VESC_CAN_DATA.pBMS_HUM->Pressure, &ind);
			// VESC Tool 6.06+ reads these optional trailing fields.
			buffer[ind++] = BMS_DATA_VERSION;
			const char *status = BMS_Get_Status_String();
			do
			{
				buffer[ind++] = (uint8_t)*status;
			} while(*status++ != '\0');
			if (reply_to != 0)
			{
				VESC_COMM_CAN_Transmit_Buffer(reply_to,buffer,ind,1);
			}
		break;

		case COMM_GET_CUSTOM_CONFIG:
		case COMM_GET_CUSTOM_CONFIG_DEFAULT:
			conf_ptr = &conf;
			conf_ind = pdata[0];

			if(conf_ind != 0) {
				break;
			}

			if(packet_id == COMM_GET_CUSTOM_CONFIG)
			{
				*conf_ptr = storage.config;
			}
			else
			{
				confparser_set_defaults_main_config_t(conf_ptr);
			}

			buffer[ind++] = packet_id;
			buffer[ind++] = conf_ind;
			ind += confparser_serialize_main_config_t(buffer + ind, conf_ptr);
			if(reply_to != 0)
			{
				VESC_COMM_CAN_Transmit_Buffer(reply_to,buffer,ind,1);
			}
		break;

		case COMM_SET_CUSTOM_CONFIG:
			if(len < 1)
			{
				break;
			}
			conf_ptr = &conf;
			conf_ind = pdata[0];

			if(conf_ind == 0 &&
				 confparser_deserialize_main_config_t(pdata + 1, len - 1, conf_ptr))
			{
				if(conf_ptr->can_baud_rate != storage.config.can_baud_rate)
				{
					baud_changed = true;
				}
				if(conf_ptr->short_circuit_detection_voltage != storage.config.short_circuit_detection_voltage ||
					 conf_ptr->short_circuit_detection_time != storage.config.short_circuit_detection_time)
				{
					DVC1124_config_changed = true;
				}
				storage.config = *conf_ptr;
				Balance_Temperature_Task(false);
				if(!Power_Balance_Allowed())
				{
					Balance_Stop();
				}
				Flash_Write_Storage();
				if(baud_changed)
				{
					CAN_Config();
				}
				if(DVC1124_config_changed)
				{
					DVC1124_Init();
				}

				buffer[ind++] = packet_id;
				if (reply_to != 0)
				{
					VESC_COMM_CAN_Transmit_Buffer(reply_to,buffer,ind,1);
				}
			}
			else if(reply_to != 0)
			{
				VESC_Printf(reply_to, "Warning: Could not set configuration");
			}
		break;

		case COMM_GET_CUSTOM_CONFIG_XML:
			conf_ind = pdata[ind++];

			if(conf_ind != 0)
			{
				break;
			}

			int32_t len_conf = buffer_get_int32(pdata, &ind);
			int32_t ofs_conf = buffer_get_int32(pdata, &ind);
			uint32_t config_xml_size =
				(uint32_t)((uintptr_t)_binary_bms_config_bin_end -
					(uintptr_t)_binary_bms_config_bin_start);

			if(len_conf < 0 || ofs_conf < 0 ||
				 (uint32_t)ofs_conf > config_xml_size ||
				 (uint32_t)len_conf > config_xml_size - (uint32_t)ofs_conf ||
				 len_conf > (RX_BUFFER_SIZE - 18))
			{
				break;
			}

			ind = 0;
			buffer[ind++] = packet_id;
			buffer[ind++] = conf_ind;
			buffer_append_int32(buffer, (int32_t)config_xml_size, &ind);
			buffer_append_int32(buffer, ofs_conf, &ind);
			memcpy(buffer + ind, _binary_bms_config_bin_start + ofs_conf, len_conf);
			ind += len_conf;
			if(reply_to != 0)
			{
				VESC_COMM_CAN_Transmit_Buffer(reply_to,buffer,ind,1);
			}
		break;

		case COMM_JUMP_TO_BOOTLOADER_ALL_CAN_HW:
		case COMM_JUMP_TO_BOOTLOADER_HW:
		case COMM_JUMP_TO_BOOTLOADER_ALL_CAN:
		case COMM_JUMP_TO_BOOTLOADER:
			if(
				(packet_id == COMM_JUMP_TO_BOOTLOADER_ALL_CAN_HW || packet_id == COMM_JUMP_TO_BOOTLOADER_HW) &&
				!VESC_Check_Command_HW(pdata,&ind)
			)
			{
				break;
			}
			if(!flash_bootloader)
			{
				Flash_Enter_Bootloader();
			}
		break;

		case COMM_ERASE_NEW_APP_ALL_CAN_HW:
		case COMM_ERASE_NEW_APP_HW:
		case COMM_ERASE_NEW_APP_ALL_CAN:
		case COMM_ERASE_NEW_APP:
			if(
				(packet_id == COMM_ERASE_NEW_APP_ALL_CAN_HW || packet_id == COMM_ERASE_NEW_APP_HW) &&
				!VESC_Check_Command_HW(pdata,&ind)
			)
			{
				break;
			}
			flash_firmware_size = buffer_get_uint32(pdata,&ind);
			// not compatible with vesc bms bootloader, so repurpose the firmware
			// update command to flash the bootloader based on firmware size
			flash_bootloader = flash_firmware_size <= FLASH_BOOTLOADER_END_ADDRESS - FLASH_BOOTLOADER_START_ADDRESS;
			if(flash_bootloader)
			{
				// to protect the bootloader from being erased accidentally, erase
				// will actually happen right before writing the first chunk of the new
				// bootloader after we've verified that it includes the correct hardware
				// identifier
				flash_res = true;
			}
			else
			{
				flash_res = Flash_Erase_New_Firmware(flash_firmware_size);
			}

			ind = 0;
			buffer[ind++] = COMM_ERASE_NEW_APP;
			buffer[ind++] = flash_res;
			if(reply_to != 0)
			{
				VESC_COMM_CAN_Transmit_Buffer(reply_to,buffer,ind,1);
			}
		break;

		case COMM_ERASE_BOOTLOADER_ALL_CAN_HW:
		case COMM_ERASE_BOOTLOADER_HW:
		case COMM_ERASE_BOOTLOADER_ALL_CAN:
		case COMM_ERASE_BOOTLOADER:
			// not compatible with vesc bms bootloader, always reply false here
			ind = 0;
			buffer[ind++] = COMM_ERASE_BOOTLOADER;
			buffer[ind++] = 0;
			if(reply_to != 0)
			{
				VESC_COMM_CAN_Transmit_Buffer(reply_to,buffer,ind,1);
			}
		break;

		case COMM_WRITE_NEW_APP_DATA_ALL_CAN_HW:
		case COMM_WRITE_NEW_APP_DATA_HW:
		case COMM_WRITE_NEW_APP_DATA_ALL_CAN:
		case COMM_WRITE_NEW_APP_DATA:
			if(
				(packet_id == COMM_WRITE_NEW_APP_DATA_ALL_CAN_HW || packet_id == COMM_WRITE_NEW_APP_DATA_HW) &&
				!VESC_Check_Command_HW(pdata,&ind)
			)
			{
				break;
			}
			uint32_t new_firmware_offset = buffer_get_uint32(pdata,&ind);
			if(new_firmware_offset == 0)
			{
				flash_firmware_size = buffer_get_uint32(pdata,&ind);
				ind -= 4;
				flash_bootloader = flash_firmware_size <= FLASH_BOOTLOADER_END_ADDRESS - FLASH_BOOTLOADER_START_ADDRESS;
			}
			if(flash_bootloader)
			{
				flash_res = true;
				// VESC Tool prepends firmware with 4 bytes firmware size and 2 bytes
				// crc, this needs to be skipped when flashing the bootloader, while
				// taking care write whole words to flash.
				if(new_firmware_offset == 0)
				{
					ind += 6;
					len -= 2;
					// to protect the bootloader from being erased accidentally, check the
					// first chunk for the correct hardware identifier, and then erase
					// before performing the first write
					flash_res = (
						Flash_Verify_Bootloader_Image_Hardware_Identifier(new_firmware_offset,pdata+ind, len-ind) &&
						Flash_Erase_Bootloader()
					);
				}
				else
				{
					new_firmware_offset -= 8;
					// prepend with unaligned bytes from previous chunk
					ind -= 2;
					*(uint16_t*)(pdata+ind) = flash_prev_trailing_bytes;
					// skip last bytes from middle chunks
					if(new_firmware_offset+len-ind < flash_firmware_size)
					{
						len -= 2;
					}
					// write final chunk to end
					else
					{
						// Pad to multiple of 4 bytes
						while(((len-ind) % 4) != 0)
						{
							pdata[len++] = 0;
						}
					}
				}
				flash_res = flash_res && Flash_Write_Bootloader(new_firmware_offset,pdata+ind, len-ind);
				flash_prev_trailing_bytes = *(uint16_t*)(pdata+len);
			}
			else
			{
				// Pad to multiple of 4 bytes
				while(((len-ind) % 4) != 0)
				{
					pdata[len++] = 0;
				}
				flash_res = Flash_Write_New_Firmware(new_firmware_offset,pdata+ind, len-ind);
			}

			ind = 0;
			buffer[ind++] = COMM_WRITE_NEW_APP_DATA;
			buffer[ind++] = flash_res;
			buffer_append_uint32(buffer,new_firmware_offset,&ind);
			if(reply_to != 0)
			{
				VESC_COMM_CAN_Transmit_Buffer(reply_to,buffer,ind,1);
			}
		break;

		case COMM_FORWARD_CAN:
			VESC_COMM_CAN_Transmit_Buffer(pdata[0],pdata+1,len-1,0);
		break;

		case COMM_BMS_SET_CHARGE_ALLOWED:
			if(len == 1 && pdata[0] <= 1)
			{
				Power_Set_Permissions(pdata[0], Flag.Balance_Allowed);
			}
		break;

		case COMM_BMS_SET_BALANCE_OVERRIDE:
		{
			if(len == 2 && pdata[0] < AFE_MAX_CELL_CNT && pdata[1] <= 2)
			{
				balance_override[pdata[0]] = pdata[1];
			}
		}
		break;

		case COMM_BMS_RESET_COUNTERS:
			BMS_Counter_Reset(pdata[0] != 0, pdata[1] != 0);
		break;

		case COMM_BMS_FORCE_BALANCE:
			if(len == 1 && pdata[0] <= 1)
			{
				Power_Set_Permissions(Flag.Charge_Allowed, pdata[0]);
			}
		break;

		case COMM_BMS_ZERO_CURRENT_OFFSET:
			// current offset is not supported
		break;

		case COMM_REBOOT:
			if(Flag.Power != 0 &&
				 Flag.Charger_ON == 0 &&
				 !VESC_CAN_Is_Moving())
			{
				Flag.Software_Reset = 1;
				Flag.Power = 3;
			}
		break;

		case COMM_SHUTDOWN:
			if(Flag.Power != 0 &&
				 Flag.Charger_ON == 0 &&
				 (pdata[0] == 1 || // force
				  !VESC_CAN_Is_Moving()))
			{
				if(pdata[1] == 1) // restart
				{
					Flag.Software_Reset = 1;
				}
				Flag.Power = 3;
			}
		break;

		case COMM_TERMINAL_CMD:
			if(len >= sizeof(buffer))
			{
				return;
			}
			// A short CAN frame may have no room for a trailing NUL.
			memcpy(buffer, pdata, len);
			while(len && (buffer[len - 1] == '\r' || buffer[len - 1] == '\n'))
			{
				len--;
			}
			buffer[len] = '\0';
			VESC_Process_Terminal_Command((char*)buffer, reply_to);
		break;

		default:
		break;
	}
}

// newlib-nano omits %f. Give each argument its own caller-owned buffer.
static const char *terminal_decimal(char *out, double value, int digits)
{
	unsigned long scale = digits == 3 ? 1000 : 100;
	double magnitude = fabs(value);
	if(!(magnitude < 1000000000.0))
	{
		return "--";
	}
	unsigned long whole = (unsigned long)magnitude;
	unsigned long fraction = (unsigned long)((magnitude - whole) * scale + 0.5);
	if(fraction == scale)
	{
		whole++;
		fraction = 0;
	}
	snprintf(out, 16, "%s%lu.%0*lu", value < 0 && (whole || fraction) ? "-" : "",
		whole, digits, fraction);
	return out;
}

#define DEC2(value) terminal_decimal((char[16]){0}, (value), 2)
#define DEC3(value) terminal_decimal((char[16]){0}, (value), 3)

static const char *terminal_quantity(char *out, double value, const char *unit)
{
	static const char *const prefixes[] = {"", "k", "M", "G", "T", "P", "E"};
	size_t index = 0;
	// Promote before rounding would display 1000.00 in the smaller unit.
	while(fabs(value) >= 999.995 && index + 1 < sizeof(prefixes) / sizeof(prefixes[0]))
	{
		value /= 1000.0;
		index++;
	}
	snprintf(out, 24, "%s %s%s", DEC2(value), prefixes[index], unit);
	return out;
}

#define AH(value) terminal_quantity((char[24]){0}, (value), "Ah")
#define WH(value) terminal_quantity((char[24]){0}, (value), "Wh")

void VESC_Process_Terminal_Command(char *str,uint8_t can_id)
{
	int i;

	VESC_Printf(can_id,"-> %s\n",str);

	if (strcmp(str, "ping") == 0)
	{
		VESC_Printf(can_id,"pong\n");
	}
	else if (strcmp(str, "fault") == 0)
	{
		bool fault = false;
		if(Flag.Overvoltage)
		{
			fault = true;
			VESC_Printf(can_id,"%s\n", BMS_Convert_Fault_To_Name(BMS_FAULT_CODE_OVERVOLTAGE));
		}
		if(Flag.Undervoltage)
		{
			fault = true;
			VESC_Printf(can_id,"%s\n", BMS_Convert_Fault_To_Name(BMS_FAULT_CODE_UNDERVOLTAGE));
		}
		if(Flag.Electric_Discharge_Overcurrent)
		{
			fault = true;
			VESC_Printf(can_id,"%s\n", BMS_Convert_Fault_To_Name(BMS_FAULT_CODE_DISCHARGE_OVERCURRENT));
		}
		if(Flag.Charging_Overcurrent)
		{
			fault = true;
			VESC_Printf(can_id,"%s\n", BMS_Convert_Fault_To_Name(BMS_FAULT_CODE_CHARGE_OVERCURRENT));
		}
		if(Flag.Short_Circuit)
		{
			fault = true;
			VESC_Printf(can_id,"%s\n", BMS_Convert_Fault_To_Name(BMS_FAULT_CODE_SHORT_CIRCUIT));
		}
		if(Flag.Overtemperature)
		{
			fault = true;
			VESC_Printf(can_id,"%s\n", BMS_Convert_Fault_To_Name(BMS_FAULT_CODE_OVERTEMPERATURE));
		}
		if(Flag.Lowtemperature)
		{
			fault = true;
			VESC_Printf(can_id,"%s\n", BMS_Convert_Fault_To_Name(BMS_FAULT_CODE_LOWTEMPERATURE));
		}
		if(!fault)
		{
			fault = true;
			VESC_Printf(can_id,"%s\n", BMS_Convert_Fault_To_Name(BMS_FAULT_CODE_NONE));
		}
	}
	else if (strcmp(str, "faults") == 0)
	{
		if(logged_faults.index == 0)
		{
			VESC_Printf(can_id,"No faults registered\n");
		}
		else
		{
			VESC_Printf(can_id,"The following faults were registered since start:\n");
			for(i = logged_faults.index - 1;i >= 0;i--) {
				VESC_Printf(
					can_id,
					"Fault            : %s\n"
					"Fault Age        : %lu s\n"
					"Current IC       : %s A\n"
					"Temp Batt        : %s deg C\n"
					"Temp IC          : %s deg C\n"
					"Temp PCB         : %s deg C\n"
					"V Cell Min       : %s V\n"
					"V Cell Max       : %s V\n",
					BMS_Convert_Fault_To_Name(logged_faults.faults[i].fault),
					(unsigned long)((logged_faults.time_ms - logged_faults.faults[i].fault_time_ms) / 1000),
					DEC2(logged_faults.faults[i].current_ic),
					DEC2(logged_faults.faults[i].temp_batt),
					DEC2(logged_faults.faults[i].temp_ic),
					DEC2(logged_faults.faults[i].temp_pcb),
					DEC3(logged_faults.faults[i].v_cell_min),
					DEC3(logged_faults.faults[i].v_cell_max)
				);
			}
		}
	}
	else if (strcmp(str, "faults_clear") == 0)
	{
		logged_faults.index = 0;
		VESC_Printf(can_id,"Cleared.\n");
	}
	else if (strcmp(str, "volt") == 0)
	{
		VESC_Printf(can_id,"Input voltage: %s\n",DEC2(VESC_CAN_DATA.pBMS_V_TOT->Total_Voltage.f));
	}
	else if (strcmp(str, "hw_status") == 0)
	{
		uint8_t* uid =(uint8_t*)UID_BASE;
		VESC_Printf(
			can_id,
			"Hardware: %s\n"
			"Firmware: %d.%d\n"
			"UUID: %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X\n"
			"Charging: %s\n"
			"Balancing: %s\n"
			"Charge Allowed: %s\n"
			"Balance Allowed: %s\n"
			"Charge OK: %s\n"
			"CAN TX queue now: %d highest: %d max: %d\n"
			"CAN RX queue now: %u highest: %u max: %d\n"
			"CAN RX drops: %lu FIFO overruns: %lu CRC errors: %lu\n"
			"Configuration flash write counter: %d\n",
			HW_NAME,
			VESC_FW_VERSION_MAJOR,
			VESC_FW_VERSION_MINOR,
			uid[0],
			uid[1],
			uid[2],
			uid[3],
			uid[4],
			uid[5],
			uid[6],
			uid[7],
			uid[8],
			uid[9],
			uid[10],
			uid[11],
			VESC_CAN_DATA.pBMS_SOC_SOH_TEMP_STAT->Stat.bits.Is_Charging ? "true" : "false",
			VESC_CAN_DATA.pBMS_SOC_SOH_TEMP_STAT->Stat.bits.Is_Balancing ? "true" : "false",
			VESC_CAN_DATA.pBMS_SOC_SOH_TEMP_STAT->Stat.bits.Is_Charge_Allowed ? "true" : "false",
			Power_Balance_Allowed() ? "true" : "false",
			VESC_CAN_DATA.pBMS_SOC_SOH_TEMP_STAT->Stat.bits.Is_Charge_OK ? "true" : "false",
			can_tx_queue_size,
			can_tx_queue_size_max,
			CAN_TX_QUEUE_SIZE,
			rx_depth(__atomic_load_n(&rx_read, __ATOMIC_RELAXED),
				__atomic_load_n(&rx_write, __ATOMIC_ACQUIRE)),
			rx_high_water,
			CAN_RX_QUEUE_SIZE,
			(unsigned long)rx_drops,
			(unsigned long)rx_overruns,
			(unsigned long)rx_crc_errors,
			storage.conf_flash_write_cnt
		);
	}
	else if (strcmp(str, "fw_info") == 0)
	{
		VESC_Printf(can_id, "Version: %s", VERSION);
#ifdef GIT_REF_NAME
		VESC_Printf(can_id, "Git Ref: %s", GIT_REF_NAME);
#endif
#ifdef GIT_COMMIT_SHA
		VESC_Printf(can_id, "Git Hash: %s\n", GIT_COMMIT_SHA);
#else
		VESC_Printf(can_id, " ");
#endif
	}
	else if (strcmp(str, "uptime") == 0)
	{
		VESC_Printf(can_id, "Uptime: %s s\n", DEC2(Software_Counter_1ms.System_Time / 1000.0));
	}
	else if (strcmp(str, "bms_stats") == 0)
	{
		float capacity = storage.config.battery_capacity_ah;
		bms_lifetime_stats_t stats = BMS_Counter_Stats(capacity);
		VESC_Printf(can_id,
			"Equivalent full cycles: %s\n"
			"Configured capacity: %s\n"
			"Lifetime charged: %s / %s\n"
			"Lifetime discharged: %s / %s\n"
			"Total throughput: %s / %s\n",
			DEC2(stats.equivalent_cycles), AH(capacity),
			AH(stats.charged_ah), WH(stats.charged_wh),
			AH(stats.discharged_ah), WH(stats.discharged_wh),
			AH(stats.charged_ah + stats.discharged_ah),
			WH(stats.charged_wh + stats.discharged_wh));
	}
	else if (strcmp(str, "bms_cell_res") == 0)
	{
		cell_resistance_result_t result;
		cell_resistance_diagnostics_t diagnostics;
		DVC1124_Sample_Diagnostics samples;
		const char *quality;

		BMS_Cell_Resistance_Get_Diagnostics(&diagnostics);
		DVC1124_Get_Sample_Diagnostics(&samples);
		VESC_Printf(can_id,
			"Cell DCIR (mOhm); first voltage scan >=1s after step; I+ discharge.\n"
			"V:%lu/%lu CC2:%lu/%lu cal:%u calls:%lu | events:%lu ok:%lu abort:%lu\n"
			"Last scan interval:%lums period write errors:%lu\n"
			"I:%ld base:%ld dI:%ldmA cand:%s bal:%lu gap:%lu invalid:%lu jfail:%lu\n"
			"Cell\tR\tSpread\tN\tTempC\tQuality\n",
			(unsigned long)samples.vadc_ready,
			(unsigned long)samples.voltage_reads_ok,
			(unsigned long)samples.cc2_ready,
			(unsigned long)samples.cc2_reads_ok,
			(unsigned int)samples.current_calibration_done,
			(unsigned long)samples.resistance_calls,
			(unsigned long)diagnostics.candidates,
			(unsigned long)diagnostics.accepted_events,
			(unsigned long)diagnostics.unstable_aborts,
			(unsigned long)samples.voltage_interval_ms,
			(unsigned long)samples.period_write_errors,
			(long)(diagnostics.last_current_a * 1000.0f),
			(long)(diagnostics.baseline_current_a * 1000.0f),
			(long)(diagnostics.last_delta_current_a * 1000.0f),
			diagnostics.candidate_active ? "yes" : "no",
			(unsigned long)diagnostics.balancing_samples_skipped,
			(unsigned long)diagnostics.sample_gap_resets,
			(unsigned long)diagnostics.invalid_sample_resets,
			(unsigned long)diagnostics.journal_write_failures);
		for(i = 0; i < storage.config.cell_num; i++)
		{
			long resistance_x100;
			long spread_x100;
			if(!BMS_Cell_Resistance_Get((uint8_t)i, &result))
			{
				VESC_Printf(can_id, "C%d\t--\t--\t0\t--\tNo data\n",
					i + 1);
				continue;
			}

			if(result.sample_count < 3)
			{
				quality = "low";
			}
			else if(result.sample_count < 5)
			{
				quality = "med";
			}
			else if(result.spread_milliohms <=
					result.median_milliohms * 0.2f)
			{
				quality = "high";
			}
			else
			{
				quality = "scatter";
			}

			resistance_x100 =
				(long)(result.median_milliohms * 100.0f + 0.5f);
			spread_x100 =
				(long)(result.spread_milliohms * 100.0f + 0.5f);
			if(result.has_temperature)
			{
				long temperature_x10 =
					(long)(result.median_temperature_c * 10.0f +
						(result.median_temperature_c >= 0.0f ?
						 0.5f : -0.5f));
				long temperature_fraction = temperature_x10 % 10;
				if(temperature_fraction < 0)
				{
					temperature_fraction = -temperature_fraction;
				}
				VESC_Printf(can_id,
					"C%d\t%ld.%02ld\t%ld.%02ld\t%d\t%ld.%ld\t%s\n",
					i + 1, resistance_x100 / 100, resistance_x100 % 100,
					spread_x100 / 100, spread_x100 % 100,
					result.sample_count, temperature_x10 / 10,
					temperature_fraction, quality);
			}
			else
			{
				VESC_Printf(can_id, "C%d\t%ld.%02ld\t%ld.%02ld\t%d\t--\t%s\n",
					i + 1, resistance_x100 / 100, resistance_x100 % 100,
					spread_x100 / 100, spread_x100 % 100,
					result.sample_count, quality);
			}
		}
		VESC_Printf(can_id,
			"Quality is a sample-count/scatter indicator, not a calibrated uncertainty.\n");
	}
	else if (strcmp(str, "help") == 0)
	{
		// Keep each COMM_PRINT below the long-offset CAN fragmentation boundary.
		VESC_Printf(
			can_id,
			"Valid commands are:\n"
			"help          Show this list\n"
			"ping          Reply with pong\n"
			"fault         Show current fault\n"
			"faults        Show stored faults and conditions\n"
			"faults_clear  Clear stored faults"
		);
		VESC_Printf(
			can_id,
			"volt           Show input voltage\n"
			"hw_status      Show hardware status\n"
			"fw_info        Show firmware details\n"
			"uptime         Show seconds since boot\n"
			"bms_stats      Show equivalent full cycles and lifetime throughput\n"
			"bms_cell_res   Show per-cell discharge resistance (DCIR)\n"
		);
	}
	else
	{
		VESC_Printf(
			can_id,
			"Invalid command: %s\n"
			"type help to list all available commands\n",
			str
		);
	}
}
