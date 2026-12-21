#include "joint_output_command.h"
#include <assert.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
static void ok(const char *s, unsigned ax, unsigned mode, float expected)
{
 uint8_t a=99,m=99;float v=999;
 assert(joint_output_decode((const uint8_t*)s,(uint32_t)strlen(s),&a,&m,&v));
 assert(a==ax && m==mode && fabsf(v-expected)<.0001f);
}
static void bad(const char *s)
{
 uint8_t a=99,m=99;float v=999;
 assert(!joint_output_decode((const uint8_t*)s,(uint32_t)strlen(s),&a,&m,&v));
 assert(a==99 && m==99 && v==999);
}
int main(void)
{
 ok("JP1=2",0,1,16);ok("JP2=-5",1,1,-40);
 ok("JV1=7.5",0,2,60);ok("JV2=-7.5",1,2,-60);
 ok("JP1=+0.5",0,1,4);ok("JV2=0",1,2,0);
 bad("");bad("JP1=");bad("JP1=+");bad("JP1=.");
 bad("JP1=5.1");bad("JP1=-5.1");bad("JV2=7.6");
 bad("JP3=1");bad("JP1=1x");bad("JP1=1.2.3");
 bad("JP1=NAN");bad("JP1=INF");bad("JV1=1E2");
 bad("JP1=999999999999999999999999999999");
 assert(fabsf(joint_output_ramp_delta(60,.01f)-.24f)<.00001f);
 assert(fabsf(joint_output_ramp_delta(-60,.02f)+.48f)<.00001f);
 assert(joint_output_ramp_delta(.1f,.01f)==.1f);
 assert(joint_output_ramp_delta(60,.1f)==0);
 puts("Output command parser and bounds tests passed");return 0;
}
