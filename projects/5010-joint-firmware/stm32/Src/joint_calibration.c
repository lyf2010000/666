#include "main.h"
#include "joint_calibration_record.h"
#include <string.h>
/* Reserved last 8 KiB; this implementation deliberately requires the
 * inspected 512-KiB, DBANK=1, unswapped configuration. No option bytes changed. */
static const uint32_t slot_address[2]={0x0807e000u,0x0807f000u};
static int layout_ok(void)
{
 return *(const uint16_t*)FLASHSIZE_BASE==512u &&
 (FLASH->OPTR & FLASH_OPTR_DBANK) && !(FLASH->OPTR & FLASH_OPTR_BFB2) &&
 !(SYSCFG->MEMRMP & SYSCFG_MEMRMP_FB_MODE);
}
static int newest(joint_cal_record_t r[2])
{
 int a,b;
 if(!layout_ok()) return -1;
 memcpy(&r[0],(const void*)slot_address[0],sizeof(r[0]));
 memcpy(&r[1],(const void*)slot_address[1],sizeof(r[1]));
 a=joint_cal_record_valid(&r[0]); b=joint_cal_record_valid(&r[1]);
 if(!a&&!b) return -1;
 if(!a) return 1;
 if(!b) return 0;
 return (int32_t)(r[1].sequence-r[0].sequence)>0 ? 1:0;
}
int joint_cal_load(uint16_t zero[2],uint32_t *sequence)
{
 joint_cal_record_t r[2];int i=newest(r);
 if(i<0)return 0;
 zero[0]=(uint16_t)r[i].zero[0];zero[1]=(uint16_t)r[i].zero[1];
 *sequence=r[i].sequence;return 1;
}
int joint_cal_save(const uint16_t zero[2])
{
 joint_cal_record_t old[2],record;
 FLASH_EraseInitTypeDef erase={0};
 uint32_t page_error,offset;uint64_t data;int i,target,ok=0;
 uint16_t verify[2];uint32_t sequence;
 if(!layout_ok()||zero[0]>=16384u||zero[1]>=16384u||
 (TIM1->BDTR&TIM_BDTR_MOE)||(TIM8->BDTR&TIM_BDTR_MOE)||
 HAL_GPIO_ReadPin(M1_DRV_EN_GPIO_Port,M1_DRV_EN_Pin)!=GPIO_PIN_RESET||
 HAL_GPIO_ReadPin(M2_DRV_EN_GPIO_Port,M2_DRV_EN_Pin)!=GPIO_PIN_RESET) return 0;
 i=newest(old);target=i<0?0:1-i;
 record.magic=0x4a43414cu;record.version=1;record.sequence=i<0?1u:old[i].sequence+1u;
 record.signature=JOINT_CAL_SIGNATURE;record.zero[0]=zero[0];record.zero[1]=zero[1];
 record.commit=0xc011ca1bu;record.checksum=joint_cal_checksum(&record);
 if(HAL_FLASH_Unlock()!=HAL_OK)return 0;
 __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);
 erase.TypeErase=FLASH_TYPEERASE_PAGES;erase.Banks=FLASH_BANK_2;
 erase.Page=(slot_address[target]-0x08040000u)/0x800u;erase.NbPages=1;
 if(HAL_FLASHEx_Erase(&erase,&page_error)!=HAL_OK)goto done;
 /* Write payload first and magic/version last. Preserve the other slot. */
 for(offset=8u;offset<sizeof(record);offset+=8u)
 {
  memcpy(&data,(const uint8_t*)&record+offset,8);
  if(HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD,slot_address[target]+offset,data)!=HAL_OK)goto done;
 }
 memcpy(&data,&record,8);
 if(HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD,slot_address[target],data)!=HAL_OK)goto done;
 ok=1;
done:
 (void)HAL_FLASH_Lock();
 return ok && joint_cal_load(verify,&sequence) && sequence==record.sequence &&
 verify[0]==zero[0] && verify[1]==zero[1];
}
