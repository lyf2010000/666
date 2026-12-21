#ifndef JOINT_CALIBRATION_RECORD_H
#define JOINT_CALIBRATION_RECORD_H
#include <stdint.h>
#define JOINT_CAL_SIGNATURE 0x070701ffu /* 7PP/7PP, encoder directions +1/-1 */
typedef struct {
 uint32_t magic, version, sequence, signature;
 uint32_t zero[2], checksum, commit;
} joint_cal_record_t;
typedef char joint_cal_record_size_check[(sizeof(joint_cal_record_t)==32u)?1:-1];
static __inline uint32_t joint_cal_checksum(const joint_cal_record_t *r)
{
 const uint8_t *p=(const uint8_t*)r;uint32_t x=2166136261u,i;
 for(i=0;i<24u;++i) x=(x^p[i])*16777619u;
 return x;
}
static __inline int joint_cal_record_valid(const joint_cal_record_t *r)
{
 return r->magic==0x4a43414cu && r->version==1u &&
 r->signature==JOINT_CAL_SIGNATURE && r->zero[0]<16384u && r->zero[1]<16384u &&
 r->commit==0xc011ca1bu && r->checksum==joint_cal_checksum(r);
}
int joint_cal_load(uint16_t zero[2], uint32_t *sequence);
int joint_cal_save(const uint16_t zero[2]);
#endif
