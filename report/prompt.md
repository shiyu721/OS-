# Lab6 实验提示词

以下为实验报告中根据指导书、实际源码及开发过程整理的最终提示词，与 `Lab6_Report.md`（提示词增强版）保持一致。前序 Lab2–5 的代码沿用已完成实验；Challenge 2（CFS）不实现。以下提示词为整理后的最终规范，并非逐字历史对话记录。

## 功能模块一：任务一——更新进程控制块初始化（alloc_proc）

````text
[PROMPT]
以本组已完成的 Lab5 COW 源码和教师提供的 RISC-V uCore Lab6 框架为基础，完成 kern/process/proc.c 中 lab6 function1-1 YOUR CODE update alloc_proc 标记对应的 PCB 初始化更新。先阅读 proc.h 中 proc_struct 的实际字段及 sched.h 中 run_queue 的定义，再核对 Lab5 的 alloc_proc() 和 Lab6 的 wakeup_proc()、schedule()。本任务只建立新进程的初始调度状态，不负责调度策略、进程唤醒或上下文切换。保留前序实验对内存管理、进程关系、内核栈和 COW 的实现，保留教师注释并将本任务 YOUR CODE 替换为 2411690；不得为方便调度而重写 PCB 分配流程。

[RELY]
- 目标函数：static struct proc_struct *alloc_proc(void)，定义在 kern/process/proc.c；proc_struct 定义在 kern/process/proc.h。
- 原有接口及常量：kmalloc()、memset()、list_init()、PROC_UNINIT、boot_pgdir_pa、NULL。
- 调度字段：struct run_queue *rq、list_entry_t run_link、int time_slice、skew_heap_entry_t lab6_run_pool、uint32_t lab6_stride、uint32_t lab6_priority。
- 数据结构接口：libs/list.h 的 list_init()，libs/skew_heap.h 的 skew_heap_init()；不自行定义第二套链表或堆节点结构。
- 后续调用：do_fork() 在初始化 PCB 和其他资源完成后调用 wakeup_proc()；sched_class_enqueue() 根据实际调度类执行入队。Challenge 1 的 challenge_burst 与 challenge_estimate 是另行增加的字段，不属于教师要求的六项基础更新。

[GUARANTEE]
- 保持 alloc_proc() 的签名、返回值语义和原有资源所有权不变。申请失败返回 NULL；申请成功返回独立、未入队的 PCB。
- 完整初始化六项 Lab6 调度字段，确保同一 PCB 可被 RR 或 Stride 调度类合法接管。
- 保留前序的清零操作、PROC_UNINIT、pid=-1、boot_pgdir_pa、list_link、hash_link 等初始化；不要删除前序代码或修改前序学号标记。
- 不增加运行队列数量，不改变当前进程，不触发 schedule()；保留评分脚本及原有测试。

[SPECIFICATION]
- 分配与失败路径：继续使用 kmalloc(sizeof(*proc))，只有 proc 非空才执行原有 memset 和后续初始化。不能在分配失败时解引用 proc，也不能额外申请动态队列节点，调度节点直接嵌入 PCB。
- rq：明确设置为 NULL，表示 PCB 尚不属于任何运行队列。不要将其设为全局 rq，也不要用当前进程的 rq 初始化子进程。进程状态与队列归属由后续框架共同维护。
- run_link：调用 list_init(&proc->run_link)，使 prev、next 指向节点自身。memset 后的空指针不等价于一个合法的独立循环链表节点；RR_enqueue 将用 list_empty 检查它是否尚未链接。
- time_slice：初始化为 0，由 RR/Stride 在首次入队时根据 rq->max_time_slice 分配；不要在 alloc_proc 中直接消耗时间片，也不要把未入队的进程视作正在运行。
- lab6_run_pool：调用 skew_heap_init(&proc->lab6_run_pool)，按照实际堆节点定义建立无父、无子节点的独立状态。不能将嵌入的结构体本身当作指针赋值，也不能把父进程的堆链接复制给子进程。
- lab6_stride：初始化为 0，表示尚无累计调度记录。后续 stride_enqueue 对首次调度的新进程按现有堆根调整起点；不得在此提前修改堆或计算一次调度的步长。
- lab6_priority：初始化为 1，给新进程一个合法的默认正权重，避免 Stride 中 BIG_STRIDE / priority 的除零。优先级的后续设置沿用课程提供的 lab6_set_priority()。
- 前序一致性：保留 context、tf、mm、进程亲缘关系、need_resched、runs 等字段原有的清零和初始化语义；不复制父进程的队列状态。若后续实现 Challenge 1，仅额外把 challenge_estimate 初始化为 MAX_TIME_SLICE，challenge_burst 保持清零。
- 验收：核对新 PCB 的六项初值，确认 list_empty(&proc->run_link) 成立、斜堆节点已初始化、rq 为空。结合 fork、priority 及四种调度器的创建和退出过程，检查无重复入队、非法队列访问及内存回收失败；用 make grade 的实际输出作为整体集成验证，不预先声称测试通过。
````

## 功能模块一：任务二——更新时钟中断处理（interrupt_handler）

````text
[PROMPT]
在本组 Lab3/Lab5 已实现的 RISC-V 陷阱处理基础上，完成 kern/trap/trap.c 中 lab6 function1-2 YOUR CODE update interrupt_handler 对应的时钟节拍更新。阅读 trap_dispatch()、trap()、clock_set_next_event()、sched_class_proc_tick() 以及当前调度器的 proc_tick 接口，理解硬件时钟、内核计数、调度标记和实际上下文切换四者的区别。时钟中断应将策略决定权交给统一调度框架，使同一 trap 代码能够支持 RR、Stride 及 Challenge 1 的非抢占策略。仅修改必要的时钟分支，保留 Lab5 系统调用与 COW 缺页处理路径、其他中断处理逻辑和教师实验标记。

[RELY]
- 目标函数：static void interrupt_handler(struct trapframe *tf)，以当前 trap.c 的文件内定义为准；struct trapframe 中的 cause 字段保存 scause 对应的陷阱原因。
- 中断原因与类型：uintptr_t、IRQ_S_TIMER、current、NULL、ticks；RV64 scause 最高位标识中断，低位表示原因编号。
- 已有时钟接口：kern/driver/clock.c 的 clock_set_next_event()、clock.h 中的时钟声明；本实验已有时钟初始化及节拍频率，不重新设置时间基准。
- 调度接口：kern/schedule/sched.h 中 sched_class_proc_tick(struct proc_struct *proc)，sched.c 中的 idleproc 特殊处理、sched_class->proc_tick()，proc_struct 中的 time_slice 和 need_resched。
- 陷阱返回路径：trap_dispatch()、trap()、trap_in_kernel()、schedule()；异常处理继续使用 exception_handler()，不将系统调用或 COW 缺页当成时钟中断。

[GUARANTEE]
- 保持 interrupt_handler() 的实际 static 声明和参数类型；保留原有 IRQ 解析及非时钟中断处理语义。
- 每次合法 IRQ_S_TIMER 处理时设置下一次时钟事件、累加一次 ticks；仅在 current 非空时转发一次调度节拍。
- 不在中断处理函数中直接实现 RR 或 Stride，不直接修改普通进程的 time_slice、stride 或优先级，不直接调用 schedule()。
- 保留用户态陷阱返回前的 need_resched 检查、Lab5 异常处理及 COW 权限保护；保留实验标记并填入学号 2411690。

[SPECIFICATION]
- 原因识别：从 tf->cause 屏蔽最高中断标志位，使用 uintptr_t 宽度计算掩码，保留原有 IRQ_S_TIMER 判断。不使用固定的 32 位掩码导致 RV64 原因解析错误，也不把所有 trap 都当作时钟事件。
- 定时器重装：进入 IRQ_S_TIMER 分支后先执行 clock_set_next_event()，保证当前事件处理结束后仍有后续周期性时钟中断。不得只累加 ticks 而忘记重新设置时钟；不另行修改 clock.c 的频率。
- 全局时间：每次有效时钟事件执行 ticks++，不因当前进程为空、idle 或处于何种调度类而跳过计数。保持 sys_gettime() 与实验测试使用同一时钟来源。
- 节拍转发：当 current != NULL 时调用 sched_class_proc_tick(current)，不直接取用某个调度类的私有函数。框架负责区分 idleproc 和普通进程；RR/Stride 消耗时间片，FIFO/SJF 则记录 burst。若 current 为空，跳过 PCB 访问但仍保持时钟正常运行。
- 抢占位置：proc_tick 只设置必要的 need_resched 请求；实际 schedule() 保留在原有安全调度点，尤其是从用户态进入 trap 后返回用户态前。不得在当前中断处理函数中无条件切换进程，也不应把内核执行路径改造成任意点可抢占。
- 其他路径：保留原有非时钟中断的现场输出和异常处置；不修改 tf->epc，不改变 ecall 的 EPC 前移规则，也不改变 COW 缺页处理成功后重试原指令的逻辑。
- 验收：检查连续时钟事件能推进 ticks，空 current 不产生解引用，idleproc 可触发调度，RR/Stride 时间片耗尽时通过框架请求切换。运行 priority.c 与 schedbench.c，观察进程能够交替执行并退出，结合 make grade 与 init check memory pass 的实际结果确认集成行为。
````

## 功能模块二：Round Robin 调度算法

````text
[PROMPT]
按照 uCore RISC-V Lab6 实验指导书，在 kern/schedule/default_sched.c 的 lab6 function2 YOUR CODE 标记区域实现完整的 Round Robin（RR）调度类。先阅读 sched.h、proc.h、libs/list.h、sched.c 与教师测试，明确当前运行进程不在就绪队列中、pick_next 仅选择而 dequeue 负责删除、空闲进程由通用框架管理等约定。使用已有循环双向链表完成队尾入队、队首选择及时间片轮转；不要恢复 Lab5 遍历全局 proc_list 的调度策略。保持现有 COW、系统调用、通用调度流程和评分脚本不变，使用课程原有 C 接口，不额外实现另一套队列或动态节点。

[RELY]
- struct sched_class：name、init、enqueue、dequeue、pick_next、proc_tick 五个操作接口及调度类名称。
- struct run_queue：run_list、proc_num、max_time_slice、lab6_run_pool；MAX_TIME_SLICE 为教师框架的默认上限。
- struct proc_struct：rq、run_link、time_slice、need_resched、state、runs；PROC_RUNNABLE 和 idleproc 由通用调度器管理。
- libs/list.h：list_init()、list_empty()、list_add_before()、list_del_init()、list_next()；le2proc(le, run_link) 从嵌入的链表节点恢复 PCB；assert() 用于检查队列不变量。
- 框架：sched_init() 初始化全局队列；wakeup_proc() 唤醒并入队；schedule() 在本地关中断保护下依次处理当前进程、pick_next、dequeue 和 proc_run；sched_class_proc_tick() 负责转发普通进程的 tick 并特殊处理 idleproc。
- 验证依据：教师 RR Scheduler 单元测试、priority.c、make grade；保留原测试和输出检查，不为通过测试修改测试逻辑。

[GUARANTEE]
- 实现 static void RR_init(struct run_queue *rq)、static void RR_enqueue(struct run_queue *rq, struct proc_struct *proc)、static void RR_dequeue(struct run_queue *rq, struct proc_struct *proc)、static struct proc_struct *RR_pick_next(struct run_queue *rq)、static void RR_proc_tick(struct run_queue *rq, struct proc_struct *proc)。
- 定义 struct sched_class default_sched_class，名称为 RR_scheduler，使用指定成员初始化器将五个函数绑定至正确接口，保持可被 sched.c 引用。
- 确保队列中的每个 PCB 仅出现一次，rq 指向所属队列，proc_num 等于实际链表节点数量（不包括哨兵），脱队后的 run_link 恢复独立状态。
- 空队列选择返回 NULL，时间片耗尽请求调度但不直接切换进程，禁止时间片不断递减至负数。保留 lab6 function2 及学号 2411690 标记。

[SPECIFICATION]
- RR_init()：使用 list_init(&rq->run_list) 建立空的循环双向链表，设置 proc_num=0、lab6_run_pool=NULL。若 max_time_slice 已为有效正数，保留框架传入值；若为零或负数，恢复 MAX_TIME_SLICE，使独立构造的 run_queue 也能通过初始化后使用。不得在初始化阶段插入虚拟进程或将哨兵计入 proc_num。
- RR_enqueue()：首先断言 proc->rq==NULL 且 list_empty(&proc->run_link)，拒绝重复入队或跨队列错误；使用 list_add_before(&rq->run_list,&proc->run_link) 将进程插入队尾，而不是在头结点后插入导致后进先出。只有 time_slice<=0 或 time_slice>rq->max_time_slice 时才将其恢复为最大时间片；对主动 yield 后仍在合法范围内的时间片保持原值。最后将 proc->rq 设为 rq 并将 proc_num 增加一次。不得重置 runs、need_resched、lab6_priority 或 stride 字段。
- RR_dequeue()：断言 proc->rq==rq、run_link 已连接且 proc_num>0。通过 list_del_init() 同时删除节点和恢复独立链表状态，再将 proc->rq 清空、proc_num 减一。必须支持删除唯一节点或队列中间节点；删除最后一个进程后链表重新为空且计数为零，不释放 PCB 本身，也不重新分配其时间片。
- RR_pick_next()：先用 list_empty(&rq->run_list) 判断空队列，为空返回 NULL；非空时用 list_next() 取得队首节点，再用 le2proc(...,run_link) 返回 PCB。不得将链表哨兵转换为 PCB，不在此删除节点、更新 proc_num 或调用 proc_run；框架会紧接着调用 dequeue，因此重复删除将破坏队列。
- RR_proc_tick()：仅当 time_slice>0 时减一；当 time_slice<=0 时置 need_resched=1。已耗尽的时间片不再继续减少，已有 need_resched 请求不能被清除。不能在 tick 中重置时间片或立即调用 schedule，时间片补充与实际切换分别由入队和通用框架负责。idleproc 的 tick 由 sched_class_proc_tick 特殊处理，不在 RR 就绪队列中另行插入 idleproc。
- 并发约定：当前实验为单核，队列修改沿用框架的本地中断保护；不要在各接口中无条件开启中断，也不要把当前实现描述为多核安全。普通运行进程离开就绪队列，但仍可由 tick 接口更新时间片，不以 proc->rq==rq 作为 tick 的前提。
- 边界验证：初始化后 pick_next 返回 NULL；依次加入 A、B、C 后首次选择 A；删除 A 后选择 B，再将 A 入队应位于 C 之后；删除最后节点后计数为零。检查 time_slice=0、负数、超上限和有效剩余值的入队行为；对时间片为 1 的进程调用一次 tick，应得到 0 和 need_resched=1，再次 tick 不应变为 -1。
- 集成验收：在 sched_init 中通过 LAB6_USE_RR 选择 default_sched_class，确认启动输出 RR_scheduler；运行 priority.c 观察不同优先级进程的 acc 大致接近，检查全部用户进程退出和内存回收；再通过 make grade 核对 RR Scheduler 项。记录实际输出与任何偏差，不编造调度结果。
````

## 功能模块三：Stride Scheduling 调度算法

````text
[PROMPT]
根据 Lab6 指导书，在 kern/schedule/default_sched_stride.c 的 lab6 function3 YOUR CODE 标记区域实现基于斜堆的 Stride Scheduling 调度类。先核对 libs/skew_heap.h 的节点结构和比较器返回值约定、sched.h 的 run_queue 与 sched_class、proc.h 中的 lab6_stride 和 lab6_priority 类型，以及 schedule() 选择后立即出队的调用顺序。算法以累计 stride 最小的可运行进程为下一调度对象，以 BIG_STRIDE/priority 为每次被选中的步长，使固定可运行集合中的长期调度份额近似正比于优先级。实现必须处理 32 位环绕、非法零优先级、极大优先级引起的零步长，以及堆根更新和节点生命周期，不得用普通无符号数值排序代替环绕比较。保留已经完成的 RR、前序 Lab5 COW 和教师评分测试，仅在必要的调度类声明或选择位置进行最小衔接修改。

[RELY]
- struct sched_class：init、enqueue、dequeue、pick_next、proc_tick；struct run_queue：lab6_run_pool 根指针、run_list、proc_num、max_time_slice。
- struct proc_struct：lab6_run_pool 嵌入斜堆节点、uint32_t lab6_stride、uint32_t lab6_priority、runs、rq、time_slice、need_resched。
- 类型与常量：uint32_t、int32_t、NULL、MAX_TIME_SLICE、BIG_STRIDE；使用当前 RISC-V GCC 的整数表示约定。
- libs/skew_heap.h：skew_heap_entry_t、compare_f、skew_heap_init()、skew_heap_insert()、skew_heap_remove()；插入和删除返回新堆根，比较逻辑以 comp(a,b)==-1 作为严格更小的判断。
- 容器及框架接口：le2proc(..., lab6_run_pool)、list_init()、assert()、sched_init()、schedule()、sched_class_proc_tick()、wakeup_proc()、lab6_set_priority()；教师测试及 user/priority.c。

[GUARANTEE]
- 实现 static int proc_stride_comp_f(void *a, void *b)、static void stride_init(struct run_queue *rq)、static void stride_enqueue(struct run_queue *rq, struct proc_struct *proc)、static void stride_dequeue(struct run_queue *rq, struct proc_struct *proc)、static struct proc_struct *stride_pick_next(struct run_queue *rq)、static void stride_proc_tick(struct run_queue *rq, struct proc_struct *proc)。
- 定义 struct sched_class stride_sched_class，名称为 stride_scheduler，绑定五项调度接口，保留 default_sched_class 用于 RR 切换。
- 维护实际堆根、进程 rq、嵌入堆节点与 proc_num 的一致性；空堆返回 NULL，删除唯一进程后根指针为 NULL。
- 比较器严格返回 -1、0、1；在真实 stride 差值绝对值不超过 2^31-1 的前提下保持环绕比较正确。明确这一前提，不声称支持任意跨度的动态进程集合。
- 不修改教师测试来适配实现，保留 lab6 function3 注释并使用学号 2411690。

[SPECIFICATION]
- 步长常量：定义 BIG_STRIDE 为 0x7FFFFFFFU（2^31-1）。在正优先级且所有步长不超过 BIG_STRIDE 的条件下，固定集合从满足跨度约束的初态开始，每次选择最小 stride 后增加不超过该常量的步长，可保持最大、最小理论累计值之差小于 2^31；不要使用 0xFFFFFFFF 作为 BIG_STRIDE。
- proc_stride_comp_f()：a、b 是嵌入 PCB 的斜堆节点地址，不是 PCB 地址或 stride 数值。使用 le2proc(a,lab6_run_pool) 和 le2proc(b,lab6_run_pool) 得到对应进程。先按 uint32_t 计算 p->lab6_stride - q->lab6_stride，再转换为 int32_t，在本工具链下根据差值符号返回 -1、0、1。不要直接返回原始差值，否则例如差值为 -20 时教师斜堆的 ==-1 判断会失效；不要先转换两个操作数再作带符号减法以免引入有符号溢出。
- stride_init()：初始化 run_list 哨兵、置 lab6_run_pool=NULL、proc_num=0；保留有效 max_time_slice，对非正上限恢复 MAX_TIME_SLICE。Stride 仅使用斜堆管理就绪进程，不同时把同一个进程加入链表造成两套队列状态冲突。
- stride_enqueue()：断言 proc->rq==NULL。新 PCB 已在 alloc_proc 中完成斜堆节点初始化；若 proc->runs==0、proc->lab6_stride==0 且当前堆非空，将新进程 stride 设置为当前根节点对应进程的 stride，减少从绝对零开始追赶的影响。普通重新入队的进程保留累计 stride，不能每次入队都归零，否则长期比例无法保持。调用 skew_heap_insert(rq->lab6_run_pool,&proc->lab6_run_pool,proc_stride_comp_f)，必须将返回的新根写回 rq->lab6_run_pool。若剩余时间片非正或超出上限则重置，合法剩余值保留；设置 proc->rq=rq，proc_num 增加一次。
- stride_dequeue()：断言进程属于当前队列且 proc_num>0。调用 skew_heap_remove 并接收更新后的根；支持移除根节点、普通节点及唯一节点。删除后调用 skew_heap_init(&proc->lab6_run_pool) 清除旧堆连接，再清空 rq 并递减计数。不释放 PCB，不修改其他进程的 stride，也不在删除前清空仍属于堆的节点指针。
- stride_pick_next()：堆为空直接返回 NULL，否则通过 le2proc 从根节点恢复最小 stride 的 PCB。以 priority=proc->lab6_priority 非零时的值、否则为 1 计算 pass=BIG_STRIDE/priority，若整数除法结果为零则使用 1，保证被选进程的理论累计值能够继续增长。以 uint32_t 加法执行 proc->lab6_stride += pass，允许按模 2^32 环绕。选择函数只更新被选对象并返回，不删除、不增加或减少 proc_num。由于根的比较键此时已改变，必须依赖现有 schedule() 在关中断保护下立即 dequeue 该根，中间不能进行其他堆操作；若未来改变框架顺序，应重新审查此约定。
- stride_proc_tick()：若 time_slice>0 则减一，若 time_slice<=0 则置 need_resched=1。累计 stride 在 pick_next 更新而非每 tick 重复累加；tick 不直接调用 schedule、不重设优先级、不操作斜堆。idleproc 由通用框架处理。
- 理论边界：相同初始累计值、固定可运行集合、稳定优先级和等长完整时间片时，n_i 次调度对应约 n_i*(BIG_STRIDE/p_i) 的累计值，长期选择次数近似正比于 p_i；整数取整、主动让出、有限测试窗口及动态加入会造成偏差。新进程从当前根起步只是本实现的简单策略，不能保证任意长时间睡眠后重新唤醒的进程仍满足半范围不变量；报告应说明此限制，不伪造更完整的虚拟时间机制。
- 单元验证：空堆选择返回 NULL；构造不同 stride 的多个 PCB 检查最小者被选中；验证比较结果严格为 -1/0/1，并测试跨 UINT32_MAX 的相邻累计值；检查 priority=0、极大权重及时间片耗尽；删除和重新入队后核对根、节点和计数。固定五个进程、优先级 1 至 5，执行足够多轮选择、删除和重新入队，对照长期调度次数比例。
- 集成验收：通过 sched_init 选择 stride_sched_class 并确认启动日志 stride_scheduler；运行 priority.c，记录每个子进程的 acc、时间与 sched result，比较优先级比例并分析真实波动。用 make grade 核对 Stride Scheduler、输出检查及总分；区分宿主机模拟调度次数与 QEMU 的用户程序执行计数。
````

## Challenge 1：其他基本调度算法（FIFO 与 SJF）

````text
[PROMPT]
在已经实现 RR 和 Stride 的单核 RISC-V uCore Lab6 调度框架基础上，完成 Challenge 1 的 FIFO（FCFS）和非抢占式预测型 SJF 两种扩展策略，并设计可复用的对比测试。先阅读 sched.c 中的统一调用顺序、proc_struct 的生命周期及用户库 fork/yield/waitpid/gettime_msec 接口。由于内核不能预先知道用户计算任务的真实长度，SJF 必须根据已观察的 CPU burst 预测下一段运行时间，不读取测试程序私有工作量、不根据 PID 硬编码调度顺序。保留 RR 与 Stride 的实现和评分脚本，默认仍选择 Stride；仅为新调度类、预测字段和测试程序进行必要扩展。Challenge 2 的 CFS 不实现。

[RELY]
- 调度接口：struct sched_class、struct run_queue、struct proc_struct、MAX_TIME_SLICE、sched_init()、schedule()、sched_class_proc_tick()。
- 链表操作：list_init()、list_empty()、list_add_before()、list_del_init()、list_next()、le2proc()、assert()；沿用 run_link、rq、proc_num。
- 新增状态：uint32_t challenge_burst（当前已观察 CPU tick 数）、uint32_t challenge_estimate（下一 burst 的预测长度）；uint64_t 用于安全地求平均。
- 用户程序接口：fork()、yield()、waitpid()、exit()、gettime_msec()、cprintf()、panic()；Makefile 的 TEST、TESTSTART、TESTSIZE、DEFS 构建约定。
- 已有调度类：default_sched_class 和 stride_sched_class；不改变教师 RR/Stride 单元测试、priority.c 或评分规则。

[GUARANTEE]
- 新建 kern/schedule/challenge_sched.c，实现共享的 challenge_init、challenge_enqueue、challenge_dequeue、challenge_tick，以及 fifo_pick_next、sjf_pick_next；定义 fifo_sched_class 和 sjf_sched_class，名称分别为 FIFO_scheduler、SJF_scheduler。
- 在 proc.h 增加两个预测字段并在 alloc_proc() 中初始化；在 default_sched.h 声明新调度类，在 sched_init() 中通过编译宏选择四种调度策略，保持原有对外接口。
- 新增 user/schedbench.c，以相同有限 CPU 负载比较四种算法的响应时间、周转时间和总耗时；在宿主机独立模型中补充已知任务服务时间的理想对比。
- FIFO/SJF 的普通进程 tick 不发起时间片抢占；阻塞、退出和主动 yield 仍可通过既有框架调度。保持空闲进程的原有特殊处理，避免无限运行任务被误称为可强制抢占。

[SPECIFICATION]
- 公共初始化 challenge_init()：使用 list_init() 建立空就绪链表，lab6_run_pool=NULL，proc_num=0；保留合法最大时间片，非正值恢复 MAX_TIME_SLICE。FIFO 和 SJF 共用同样的容器维护逻辑，避免引入额外队列或重复统计。
- 公共入队 challenge_enqueue()：断言 rq 为空且 run_link 独立。若 challenge_burst>0，使用指数平均 tau_new=(tau_old+t_last)/2 预测下一段长度；用 uint64_t 保存两项之和，再执行 (sum+1)/2 向上取整后转回 uint32_t，随后将 challenge_burst 清零。未观察到完整正 tick 时保留历史预测。将节点插入队尾，设置所属 rq 并增加 proc_num。不能用预测值替代真正的运行队列归属，也不能将每次预测更新等同于知道实际未来服务时间。
- 初始预测：PCB 清零后 challenge_burst 为 0，challenge_estimate 取 MAX_TIME_SLICE；后续 fork 创建的 PCB 按自身历史更新，不复制父进程已经累计的 burst。两个新增字段是 Challenge 1 的最小 PCB 扩展，不能覆盖 RR/Stride 的 time_slice 或 lab6_stride。
- 公共出队 challenge_dequeue()：检查队列归属、非空计数和节点连接状态，使用 list_del_init() 恢复独立节点，清空 rq 并递减 proc_num；不释放 PCB，也不在此重复更新预测值。
- FIFO 选择 fifo_pick_next()：若链表为空返回 NULL，否则取哨兵后的首节点并用 le2proc 转为 PCB。只选择、不删除。进程退出、阻塞或自愿 yield 后，仍可运行者由框架重新排在队尾；不根据优先级或历史预测重排 FIFO 队列。
- SJF 选择 sjf_pick_next()：从队首遍历到哨兵，维护 best 指针；初始 best=NULL，遇到更小的 challenge_estimate 才替换 best，预测相等时保留先入队进程。空队列自然返回 NULL；不改变原链表顺序、不在选择阶段出队。该实现每次选择 O(n)，并非抢占式最短剩余时间优先，也不保证长任务在持续短任务到达时不饥饿。
- 公共节拍 challenge_tick()：仅累计正在运行的普通进程的 challenge_burst；达到 0xFFFFFFFFU 时停止累加，防止无符号环绕。不得像 RR 一样在固定时间片耗尽时设置 need_resched，不清除其他原因已经设置的调度标记。依赖框架现有的主动调度点与 idleproc 处理，不修改中断频率。
- 调度类切换：在 default_sched.h 添加两个 extern 声明，sched_init() 根据 LAB6_USE_FIFO、LAB6_USE_SJF、LAB6_USE_RR 依次选择对应调度类，无这些宏时仍使用 stride_sched_class。打印选中的 name；每次换算法重新构建，避免旧对象文件保留上一次编译宏。不在运行时直接替换非空队列的数据结构。
- QEMU 测试：user/schedbench.c 创建 4 个子进程，使用 {6000000,1000000,3000000,2000000} 作为每段循环次数，每个进程执行 3 段计算并在前两段后 yield。计算使用 volatile 局部变量避免整个循环被优化删除；四种算法执行同一程序，不为某种策略修改负载。父进程记录测试起点 begin 和各次 fork 前的 born[i]，子进程记录首次运行时刻 first 与完成时刻 end，输出 response=first-born[i]、turnaround=end-born[i]、finish=end-begin。子进程通过 exit 返回周转时间，父进程按 PID waitpid 回收并求平均，输出 mean turnaround、elapsed 和 jobs；检查 fork/wait 失败并报告错误。
- 指标口径：response 为从测试记录的创建起点至子进程首次记录运行的时间，包含部分 fork/启动成本；turnaround 为创建起点至完成时刻，elapsed 为整批测试耗时，均以 gettime_msec 的离散时钟为准。平均周转时间的程序输出为整数除法结果，报告用逐项值可计算小数平均。此负载含主动 yield、COW 和系统调用开销，不把响应时间当作纯就绪等待时间，也不凭周转时间减去未测得的 CPU 服务时间推算真实等待时间。
- 模型与验收：宿主机另行构造四个同时到达、服务时间为 12、2、6、4 tick 的理想任务，计算响应、等待及周转时间，明确忽略上下文切换开销并将已知长度的理想 SJF 与实际预测型 SJF 区分。QEMU 中分别运行四个调度类、用 grep 核实启动名称、记录四个任务和均值，检查 all user-mode processes have quit 与 init check memory pass。比较单次结果时避免宣称普遍最优；如需更稳定统计，可保持相同负载重复运行。最后恢复默认 Stride 并复测官方 make grade，确认扩展没有破坏基础实验。
````
