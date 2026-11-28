#include "guard.h"
#include "board.h"
#include "measure.h"
#include "textfmt.h"
#include "meters.h"
typedef struct {
    uint32_t n,min,max,prior,miss,late;
    uint64_t sum;
    int32_t jmin,jmax;
} Meter;
static Meter meters[METER_COUNT];
static uint32_t range_errors;
static const char *const names[]={"command","pir","adc","imu","policy","audit","heartbeat","output"};
void meter_end(unsigned id,uint32_t start,uint16_t ticks,unsigned period) {
    Meter *m=&meters[id];uint32_t ms=kg_now_ms()-start;
    uint32_t dt=(uint16_t)(kg_perf_ticks()-ticks);
    if(ms>=60){++range_errors;dt=ms*1000;}
    if(period && m->n) {
        uint32_t gap=start-m->prior;
        int32_t jitter=(int32_t)gap-(int32_t)period;
        if(jitter<m->jmin)m->jmin=jitter;
        if(jitter>m->jmax)m->jmax=jitter;
        if(gap>=period*2)m->miss+=gap/period-1;
        if(dt>period*1000)++m->late;
    }
    if(!m->n || m->min>dt)m->min=dt;
    if(m->max<dt)m->max=dt;
    m->prior=start;m->sum+=dt;++m->n;
}
static Meter snapshot(unsigned id) {
    uint32_t saved=__get_PRIMASK();__disable_irq();
    Meter m=meters[id];__set_PRIMASK(saved);return m;
}
void meter_line(unsigned id,char *out,unsigned len) {
    Meter m=snapshot(id);
    kg_format(out,len,"STAT name=%s n=%u min_us=%u avg_us=%u max_us=%u jitter_min_ms=%d jitter_max_ms=%d skipped=%u late=%u\r\n",
        names[id],m.n,m.min,m.n?(unsigned)(m.sum/m.n):0,m.max,m.jmin,m.jmax,m.miss,m.late);
}
void meter_health(char *out,unsigned len,unsigned n,unsigned max,unsigned age) {
    Meter m=snapshot(METER_POLICY);
    kg_format(out,len,"HEALTH t=%u slice_n=%u slice_min_us=%u slice_avg_us=%u slice_max_us=%u cmd_n=%u cmd_max_us=%u event_age_ms=%u queue_drop=%u bus_flags=%u bus_pos=%u\r\n",
        kg_now_ms(),m.n,m.min,m.n?(unsigned)(m.sum/m.n):0,m.max,n,max,age,kg_tx_lost,(unsigned)I2C1->ISR,kg_i2c_lost);
}
void meter_system(char *out,unsigned len) {
    TaskStatus_t tasks[4];uint32_t total=0,idle=0;
    unsigned n=uxTaskGetSystemState(tasks,4,&total);
    for(unsigned i=0;i<n;++i)if(tasks[i].xTaskNumber && tasks[i].uxCurrentPriority==0)idle=tasks[i].ulRunTimeCounter;
    kg_format(out,len,"SYSTEM foreground_permille=%u stack_used=%u heap_peak=%u range_errors=%u cpu=freertos\r\n",
        total?(unsigned)((uint64_t)(total-idle)*1000/total):0,kg_stack_used(),kg_heap_peak(),range_errors);
}
