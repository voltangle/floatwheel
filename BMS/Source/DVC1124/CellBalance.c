/******************************************************************************
;  *   	@MCU				 STM32F103C8T6
;  *   	@Create Date         2023.03.16
;  *    @Official website		 http://www.devechip.com/
;  *----------------------Abstract Description---------------------------------
;  *			    						 		均衡驱动
**************************************************************************************/
#include "CellBalance.h"
/**
	* @说明	均衡控制
	* @参数	u32 vlaue 均衡位
	* @返回值	
	* @注 
*/
bool Balance_Contrl(u32 value){
	if(value<0xffffff)
	{
		g_AfeRegs.R103_R105.CB[0]=value>>16;
		g_AfeRegs.R103_R105.CB[1]=value>>8;
		g_AfeRegs.R103_R105.CB[2]=value&0xff;
		return DVC11XX_WriteRegs(AFE_ADDR_R(103),3);
	}
	return false;
}


