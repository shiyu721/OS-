#include <defs.h>
#include <list.h>
#include <proc.h>
#include <assert.h>
#include <default_sched.h>
#include <stdio.h>

//lab6 function3 2411690
#define BIG_STRIDE 0x7FFFFFFFU

static int proc_stride_comp_f(void *a, void *b)
{
    struct proc_struct *p = le2proc(a, lab6_run_pool);
    struct proc_struct *q = le2proc(b, lab6_run_pool);
    int32_t diff = (int32_t)(p->lab6_stride - q->lab6_stride);
    // The supplied skew heap requires exactly -1, not any negative value.
    return diff < 0 ? -1 : diff > 0 ? 1 : 0;
}

static void stride_init(struct run_queue *rq)
{
    list_init(&rq->run_list);
    rq->lab6_run_pool = NULL;
    rq->proc_num = 0;
    if (rq->max_time_slice <= 0) rq->max_time_slice = MAX_TIME_SLICE;
}

static void stride_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc->rq == NULL);
    // A newly created process starts at the current scheduling frontier.
    // The first dispatch of a fresh process must not cause a wraparound catch-up.
    if (proc->runs == 0 && proc->lab6_stride == 0 && rq->lab6_run_pool != NULL) {
        struct proc_struct *head = le2proc(rq->lab6_run_pool, lab6_run_pool);
        proc->lab6_stride = head->lab6_stride;
    }
    rq->lab6_run_pool = skew_heap_insert(rq->lab6_run_pool,
                                        &proc->lab6_run_pool, proc_stride_comp_f);
    if (proc->time_slice <= 0 || proc->time_slice > rq->max_time_slice)
        proc->time_slice = rq->max_time_slice;
    proc->rq = rq;
    rq->proc_num++;
}

static void stride_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc->rq == rq && rq->proc_num > 0);
    rq->lab6_run_pool = skew_heap_remove(rq->lab6_run_pool,
                                        &proc->lab6_run_pool, proc_stride_comp_f);
    skew_heap_init(&proc->lab6_run_pool);
    proc->rq = NULL;
    rq->proc_num--;
}

static struct proc_struct *stride_pick_next(struct run_queue *rq)
{
    if (rq->lab6_run_pool == NULL) return NULL;
    struct proc_struct *proc = le2proc(rq->lab6_run_pool, lab6_run_pool);
    uint32_t priority = proc->lab6_priority ? proc->lab6_priority : 1;
    uint32_t pass = BIG_STRIDE / priority;
    // Avoid a zero step even if an unusually large priority is requested.
    proc->lab6_stride += pass ? pass : 1;
    // The framework immediately dequeues this root; no other heap operation intervenes.
    return proc;
}

static void stride_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    if (proc->time_slice > 0) proc->time_slice--;
    if (proc->time_slice <= 0) proc->need_resched = 1;
}

struct sched_class stride_sched_class = {
    .name = "stride_scheduler",
    .init = stride_init,
    .enqueue = stride_enqueue,
    .dequeue = stride_dequeue,
    .pick_next = stride_pick_next,
    .proc_tick = stride_proc_tick,
};
