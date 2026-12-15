/* Host-side test of the actual scheduling classes, not a QEMU boot test. */
#include <defs.h>
#include <proc.h>
#include <default_sched.h>
#include <assert.h>
#include <string.h>
extern int printf(const char *, ...);
extern void abort(void) __attribute__((noreturn));
int cprintf(const char *fmt, ...) { /* teacher grader only emits a PASS line */
    __builtin_va_list ap; __builtin_va_start(ap,fmt);
    extern int vprintf(const char *, __builtin_va_list);
    int n=vprintf(fmt,ap); __builtin_va_end(ap); return n;
}
void __panic(const char *file, int line, const char *fmt, ...) {
    printf("FAIL %s:%d %s\n",file,line,fmt); abort();
}
void test_lab6_rr_scheduler(void);
void test_lab6_stride_scheduler(void);
static void init_proc(struct proc_struct *p, unsigned int prio) {
    memset(p,0,sizeof(*p)); list_init(&p->run_link); skew_heap_init(&p->lab6_run_pool);
    p->lab6_priority=prio;
}
/* All jobs arrive at simulated tick zero; SJF receives exact burst estimates.
 * This isolates policy behavior, not real QEMU timing or context-switch cost. */
static void compare_policies(void) {
    struct sched_class *classes[]={&fifo_sched_class,&sjf_sched_class,&default_sched_class,&stride_sched_class};
    const int service[]={12,2,6,4};
    for(int c=0;c<4;c++) {
        struct run_queue rq={0}; struct proc_struct p[4]; int left[4], first[4], finish[4];
        int t=0, n=0; classes[c]->init(&rq);
        for(int i=0;i<4;i++){init_proc(&p[i],1); p[i].challenge_estimate=service[i]; p[i].runs=1; left[i]=service[i];first[i]=-1;classes[c]->enqueue(&rq,&p[i]);}
        while(n<4){
            struct proc_struct *x=classes[c]->pick_next(&rq); assert(x!=NULL);classes[c]->dequeue(&rq,x);
            int i=x-p; if(first[i]<0)first[i]=t; x->need_resched=0;
            do {t++;left[i]--;classes[c]->proc_tick(&rq,x);}while(left[i]>0 && !x->need_resched);
            if(left[i]==0){finish[i]=t;n++;}else classes[c]->enqueue(&rq,x);
        }
        int wait=0,resp=0,turn=0;for(int i=0;i<4;i++){wait+=finish[i]-service[i];resp+=first[i];turn+=finish[i];}
        printf("Model %s: total_wait=%d total_response=%d total_turnaround=%d makespan=%d (4 jobs, ticks)\n",classes[c]->name,wait,resp,turn,t);
    }
}
int main(void) {
    test_lab6_rr_scheduler(); test_lab6_stride_scheduler();
    struct run_queue rq={0}; struct proc_struct p[5]; unsigned int counts[5]={0};
    stride_sched_class.init(&rq);
    for(int i=0;i<5;i++){init_proc(&p[i],i+1);p[i].runs=1;stride_sched_class.enqueue(&rq,&p[i]);}
    for(int j=0;j<15000;j++){
        struct proc_struct *x=stride_sched_class.pick_next(&rq); assert(x!=NULL);
        counts[x-p]++; stride_sched_class.dequeue(&rq,x); stride_sched_class.enqueue(&rq,x);
    }
    printf("Stride dispatches:");for(int i=0;i<5;i++){printf(" %u",counts[i]);assert(counts[i]>=(i+1)*1000-5 && counts[i]<=(i+1)*1000+5);}printf("\n");
    for(int i=0;i<5;i++)stride_sched_class.dequeue(&rq,&p[i]);
    assert(stride_sched_class.pick_next(&rq)==NULL);
    stride_sched_class.init(&rq);init_proc(&p[0],1);init_proc(&p[1],1);
    p[0].lab6_stride=0xfffffff0U;p[1].lab6_stride=0x10U;
    stride_sched_class.enqueue(&rq,&p[0]);stride_sched_class.enqueue(&rq,&p[1]);
    assert(stride_sched_class.pick_next(&rq)==&p[0]);stride_sched_class.dequeue(&rq,&p[0]);stride_sched_class.dequeue(&rq,&p[1]);
    printf("Stride wraparound PASS\n");
    struct sched_class *classes[]={&default_sched_class,&fifo_sched_class,&sjf_sched_class};
    for(int c=0;c<3;c++) {
        classes[c]->init(&rq); for(int i=0;i<3;i++){init_proc(&p[i],1);p[i].challenge_estimate=3-i;classes[c]->enqueue(&rq,&p[i]);}
        for(int i=0;i<3;i++){struct proc_struct *x=classes[c]->pick_next(&rq);assert(x==&p[c==2?2-i:i]);classes[c]->dequeue(&rq,x);}
        assert(classes[c]->pick_next(&rq)==NULL);printf("%s ordering PASS\n",classes[c]->name);
    }
    compare_policies();
    return 0;
}
