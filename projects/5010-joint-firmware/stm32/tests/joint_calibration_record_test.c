#include "joint_calibration_record.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void)
{
 joint_cal_record_t r,t;unsigned i;
 memset(&r,255,sizeof(r));assert(!joint_cal_record_valid(&r));
 r.magic=0x4a43414cu;r.version=1;r.sequence=1;r.signature=JOINT_CAL_SIGNATURE;
 r.zero[0]=1234;r.zero[1]=12000;r.commit=0xc011ca1bu;r.checksum=joint_cal_checksum(&r);
 assert(joint_cal_record_valid(&r));
 for(i=0;i<sizeof(r)*8;++i){t=r;((unsigned char*)&t)[i/8]^=(unsigned char)(1u<<(i%8));assert(!joint_cal_record_valid(&t));}
 t=r;t.zero[0]=16384;t.checksum=joint_cal_checksum(&t);assert(!joint_cal_record_valid(&t));
 t=r;t.signature=0;t.checksum=joint_cal_checksum(&t);assert(!joint_cal_record_valid(&t));
 t=r;t.version=2;t.checksum=joint_cal_checksum(&t);assert(!joint_cal_record_valid(&t));
 puts("Calibration record tests passed: erased, valid, 256 single-bit corruptions, bounds/signature/version");return 0;
}
