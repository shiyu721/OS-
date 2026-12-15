#include <defs.h>
#include <list.h>
#include <proc.h>
#include <assert.h>
#include <default_sched.h>

// lab6 Challenge 1 2411690: non-preemptive FCFS and predicted SJF.
static void challenge_init(struct run_queue *rq)
{
    list_init(&rq->run_list);
    rq->lab6_run_pool = NULL;
    rq->proc_num = 0;
    if (rq->max_time_slice <= 0) rq->max_time_slice = MAX_TIME_SLICE;
}
static void challenge_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc->rq == NULL && list_empty(&proc->run_link));
    // Estimate the next CPU burst from the last observed burst (alpha = 1/2).
    if (proc->challenge_burst > 0) {
        uint64_t sum = (uint64_t)proc->challenge_estimate + proc->challenge_burst;
        proc->challenge_estimate = (uint32_t)((sum + 1) / 2);
        proc->challenge_burst = 0;
    }
    list_add_before(&rq->run_list, &proc->run_link);
    proc->rq = rq;
    rq->proc_num++;
}
static void challenge_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc->rq == rq && rq->proc_num > 0 && !list_empty(&proc->run_link));
    list_del_init(&proc->run_link);
    proc->rq = NULL;
    rq->proc_num--;
}
static struct proc_struct *fifo_pick_next(struct run_queue *rq)
{
    return list_empty(&rq->run_list) ? NULL : le2proc(list_next(&rq->run_list), run_link);
}
static struct proc_struct *sjf_pick_next(struct run_queue *rq)
{
    struct proc_struct *best = NULL;
    for (list_entry_t *le = list_next(&rq->run_list); le != &rq->run_list; le = list_next(le)) {
        struct proc_struct *p = le2proc(le, run_link);
        if (best == NULL || p->challenge_estimate < best->challenge_estimate) best = p;
    }
    return best;
}
static void challenge_tick(struct run_queue *rq, struct proc_struct *proc)
{
    // Non-preemptive: account for CPU ticks without requesting rescheduling.
    if (proc->challenge_burst != 0xFFFFFFFFU) proc->challenge_burst++;
}
struct sched_class fifo_sched_class = {
    .name = "FIFO_scheduler", .init = challenge_init, .enqueue = challenge_enqueue,
    .dequeue = challenge_dequeue, .pick_next = fifo_pick_next, .proc_tick = challenge_tick,
};
struct sched_class sjf_sched_class = {
    .name = "SJF_scheduler", .init = challenge_init, .enqueue = challenge_enqueue,
    .dequeue = challenge_dequeue, .pick_next = sjf_pick_next, .proc_tick = challenge_tick,
};
