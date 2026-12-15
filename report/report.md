# 操作系统实验报告

## 实验基本信息

| 项目 | 内容 |
| --- | --- |
| 实验名称 | Lab6：进程调度、Round Robin 与 Stride Scheduling |
| 小组成员 | 2411564－刘欣怡、2411846－鞠昀慧、2411690－白诗雨 |
| 完成日期 | 2026-12-15 |

### 小组分工

本次实验包括调度器框架准备、RR 调度、Stride 调度和 Challenge 1 四部分。

| 成员 | 实验与代码工作|
| --- | --- |
| 刘欣怡 | 功能模块一：前序代码迁移、PCB 字段及定时器节拍接口核对，调度框架分析。 |
| 鞠昀慧 | 功能模块二：RR 五项接口、队列维护和时间片轮转分析。 |
| 白诗雨 | 功能模块三与 Challenge 1：Stride 比较与斜堆、FIFO/SJF、运行验证及日志整理。 |

| 成员 | 负责的报告部分 |
| --- | --- |
| 刘欣怡 | 模块一 SPEC 与 Prompt、调度框架及初始化流程。 |
| 鞠昀慧 | 模块二 SPEC 与 Prompt、RR 原理、时间片及拓展思考。 |
| 白诗雨 | 模块三 SPEC 与 Prompt、Stride 证明、Challenge 1 对比、评分结果及调试记录。 |
| 三人共同 | 核对代码、实验结果、报告与提交要求。 |

## 一、实验目的

1. 理解操作系统的处理器调度机制，掌握主动调度、被动调度与进程状态转换之间的关系。
2. 在 Lab2–5 的物理内存管理、中断异常、进程管理和系统调用基础上，理解 Lab6 的通用调度器框架。
3. 使用循环双向链表实现 Round Robin 时间片轮转，正确维护运行队列、剩余时间片与重新调度标志。
4. 使用斜堆实现 Stride Scheduling，理解优先级与 CPU 份额的关系，以及 32 位 stride 环绕比较。
5. 完成 Challenge 1，扩展 FIFO 与基于历史 CPU burst 预测的 SJF，通过相同工作负载比较调度策略的响应时间与周转时间。
6. 使用官方评分、宿主机专项测试及 QEMU 实测验证实现。Challenge 2（CFS）按本次实验安排不实现。

## 二、实验环境与 AI 工具

### 2.1 运行环境

| 项目 | 配置 |
| --- | --- |
| 开发环境 | Windows + WSL Ubuntu |
| 模拟平台 | QEMU virt，RV64，单核 |
| 模拟器 | QEMU 4.1.1 |
| 工具链 | riscv64-unknown-elf-gcc 16.1.0 |
| 构建工具 | GNU Make |
| 分页与特权级 | Sv39，U/S 模式 |
| 前序实验版本 | Lab5 COW 写时复制版本（lab5_submit.zip） |
| 调度算法 | RR、Stride、FIFO、预测型 SJF |
| 时间片 | MAX_TIME_SLICE = 5 tick，约 50 ms |
| 验证方式 | make grade、priority.c、schedbench.c、宿主机调度测试 |

### 2.2 AI 工具与模型

| 成员 | AI 编程工具 | 底层模型记录 |
| --- | --- | --- |
| 刘欣怡 | ChatGPT  | GPT-6.2  |
| 鞠昀慧 | ChatGPT  | GPT-6.2  |
| 白诗雨 | ChatGPT | GPT-6.2 |


## 三、实验整体逻辑分析

### 3.1 本章节的逻辑主线

Lab5 已经实现用户进程创建、地址空间复制、系统调用和进程回收，但调度选择仍依赖对全局进程链表的扫描。Lab6 将调度机制和策略分离：通用层负责状态变化、临界区和上下文切换，调度类负责运行队列及下一进程选择。这样可以在不改变进程切换、地址空间切换和陷阱返回机制的情况下更换调度算法。

当前执行的普通进程不在等待运行队列中，但其 state 仍为 PROC_RUNNABLE；本实验没有单独的 PROC_RUNNING 枚举。时间片耗尽只设置 need_resched，由安全的调度点完成实际切换。RR 平等分配执行机会，Stride 按权重分配执行机会，Challenge 1 则进一步体现非抢占式调度与时间片抢占的区别。

### 3.2 功能的逐步实现

1. 恢复前序 Lab2–5 代码与必要的 COW 依赖，同时保留 Lab6 教师提供的调度类接口。
2. 完成 alloc_proc() 新增调度字段的初始化，并将时钟中断接入 sched_class_proc_tick()。
3. 完成 RR 调度类，通过链表实现队尾入队、队首选择、时间片消耗及重新调度。
4. 完成 Stride 调度类，通过斜堆选择最小 stride 的进程，按优先级计算步长，并处理整数环绕。
5. 扩展 FIFO、SJF 两个调度类，构造统一测试负载，验证不同策略的性能差异。
6. 使用官方 make grade 及专项运行日志形成验证闭环，整理实际问题、修复与实验结论。

### 3.3 实现顺序与实际执行顺序

**（1）内核启动及调度器初始化**

```text
kern_init
  → pmm_init → pic_init → idt_init → vmm_init
  → sched_init → 绑定 sched_class → 初始化全局 rq
  → proc_init → 创建 idleproc、initproc → wakeup_proc
  → clock_init → intr_enable → cpu_idle
  → schedule → pick_next → dequeue → proc_run → switch_to
```

**（2）时钟中断触发抢占调度**

```text
用户进程运行 → 时钟中断 → __alltraps → SAVE_ALL
  → trap → trap_dispatch → interrupt_handler
  → clock_set_next_event → ticks++ → sched_class_proc_tick
  → RR_proc_tick / stride_proc_tick → need_resched
  → trap 返回前检查调度标志 → schedule
  → enqueue（仍可运行且非 idle）→ pick_next → dequeue
  → proc_run（若 next != current）→ switch_to
  → 被恢复进程继续原内核执行流 → __trapret → sret（适用时）
```

**（3）主动调度与进程唤醒**

`do_wait()` 在无可回收子进程但仍有子进程时进入睡眠并调用 schedule；`do_exit()` 进入僵尸状态并放弃 CPU；`do_yield()` 设置 need_resched，在用户态返回路径调用调度器。等待事件满足时 wakeup_proc 将非当前进程加入就绪队列。内核线程在本实验中不在任意中断位置强制抢占。trapframe 保存陷阱前现场，context 则用于内核执行流之间的切换，两者不能混同。

## 四、实验内容与实现

### 功能模块一：调度器框架准备、代码更新与理解

**负责人**  2411564－刘欣怡

#### 任务一：更新进程控制块初始化

**涉及文件** `kern/process/proc.c`、`kern/process/proc.h`、`libs/skew_heap.h`。

**需要实现的函数**

```c
static struct proc_struct *alloc_proc(void);
```

**功能说明与 SPEC**

新建 PCB 必须具有确定的调度状态。原有 kmalloc、memset、状态、PID、页表和进程链表初始化保持不变；新增 rq、run_link、time_slice、lab6_run_pool、lab6_stride、lab6_priority。初始化阶段不能提前入队，真正入队由 wakeup_proc 完成。

#### 最终提示词

```text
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
```

#### 实现说明

```c
proc->rq = NULL;
list_init(&proc->run_link);
proc->time_slice = 0;
skew_heap_init(&proc->lab6_run_pool);
proc->lab6_stride = 0;
proc->lab6_priority = 1;
```

| 字段 | 初始值 | 含义 |
| --- | --- | --- |
| rq | NULL | 尚未加入运行队列 |
| run_link | 独立链表节点 | RR、FIFO、SJF 的入队节点 |
| time_slice | 0 | 首次入队时由 RR/Stride 分配时间片 |
| lab6_run_pool | 初始化后的斜堆节点 | Stride 的优先队列节点 |
| lab6_stride | 0 | 初始累计调度值 |
| lab6_priority | 1 | 默认正权重，避免除零 |

Challenge 1 另外设置 `challenge_estimate = MAX_TIME_SLICE`，`challenge_burst` 由 memset 清零。PCB 分配与调度入队是两个独立步骤。

#### 实现迭代过程

**遇到的问题。** 前序 alloc_proc 不包含 Lab6 新增字段，尤其是链表和斜堆节点不能只依赖未初始化的内存。

**问题解决策略。** 明确各字段初值，利用已有链表和斜堆初始化接口，并保持 rq 为空。该问题是实现阶段的接口风险，并非已观察到的运行崩溃。

**最终结果。** 官方评分通过，后续四种调度器均可正常创建和回收测试进程。

#### 任务二：更新时钟中断处理

**涉及文件** `kern/trap/trap.c`、`kern/driver/clock.c`、`kern/schedule/sched.c`。

**需要实现的函数**

```c
static void interrupt_handler(struct trapframe *tf);
```

实际源码中的 interrupt_handler 为文件内 static 函数。

**功能说明与 SPEC**

定时器分支必须持续触发时钟事件，累加 ticks，并将当前进程交给统一调度类处理。其他中断和异常处理行为保持不变。中断处理函数不直接实现具体调度策略，也不在此直接调用 schedule。

#### 最终提示词

```text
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
```

#### 实现说明

```c
if (irq == IRQ_S_TIMER) {
    clock_set_next_event();
    ticks++;
    if (current != NULL)
        sched_class_proc_tick(current);
}
```

`clock.c` 的 timebase 为 100000，课程环境按 100 Hz 节拍运行。`sys_gettime()` 返回 `(int)ticks * 10`，测试时间以约 10 ms 为粒度。RR/Stride 在时钟节拍递减时间片；idleproc 由框架单独设置 need_resched。FIFO/SJF 的节拍接口只记录 burst，不执行时间片抢占。

#### 实现迭代过程

**遇到的问题。** 如果继续使用 Lab5 直接设置 need_resched 的做法，调度类无法根据自己的规则维护时间片，非抢占式策略也难以接入。

**问题解决策略。** 将时钟事件与具体调度规则解耦，使用 sched_class_proc_tick() 转发，并在 current 非空时才访问 PCB。

**最终结果。** priority 和 schedbench 均正常运行，说明时钟、用户态返回与进程切换路径能够协同工作。

#### 任务三：调度器框架理解题

**（1）调度类结构体及调用时机**

| 接口 | 作用及调用时机 |
| --- | --- |
| name | 调度类名称，sched_init 打印 |
| init | 内核启动时初始化运行队列 |
| enqueue | 唤醒非当前进程，或调度时重新加入仍可运行的当前进程 |
| dequeue | pick_next 后从等待队列删除选中的进程 |
| pick_next | schedule 中选择下一进程，空队列返回 NULL |
| proc_tick | 时钟中断时更新当前进程调度状态 |

函数指针实现策略与机制解耦。框架只依赖统一接口，不必了解 RR 或 Stride 的内部数据结构。

**（2）运行队列结构体分析**

实际 Lab5 源码没有独立的 `struct run_queue`，由全局 proc_list 保存进程并扫描可运行项。Lab6 新增了如下运行队列：

```c
struct run_queue {
    list_entry_t run_list;
    unsigned int proc_num;
    int max_time_slice;
    skew_heap_entry_t *lab6_run_pool;
};
```

| 字段 | 作用 |
| --- | --- |
| run_list | 链表哨兵，支持 RR、FIFO、SJF |
| proc_num | 当前等待队列中进程数，不含正在运行的进程 |
| max_time_slice | RR/Stride 时间片上限 |
| lab6_run_pool | 斜堆根，空队列时为 NULL |

两种数据结构是为了支持不同调度策略，不要求同一个进程同时加入链表和斜堆。独立运行队列避免调度时扫描睡眠、僵尸等不具备运行资格的进程。

**（3）框架函数实现变化**

| 函数 | Lab5 | Lab6 |
| --- | --- | --- |
| sched_init() | 无独立调度类初始化流程 | 绑定调度类、初始化全局运行队列 |
| wakeup_proc() | 改变进程状态、清除等待标记 | 另外通过 enqueue 将非当前进程加入队列 |
| schedule() | 扫描全局 proc_list 选择可运行进程 | 调用 enqueue、pick_next、dequeue，必要时切换进程 |

`wakeup_proc()` 在本地中断保护下拒绝僵尸进程，避免重复唤醒造成重复入队。`schedule()` 保存并关闭本地中断、清除当前 need_resched，将仍可运行的非 idle 进程入队，选中下一进程并出队；无进程则选 idleproc，增加 next->runs，只有 next 与 current 不同时才调用 proc_run。最后恢复原中断状态。局部关中断在此单核环境下保护调度操作，但不能替代多核队列锁。

**（4）调度类初始化流程**

`kern_init()` 在 `vmm_init()` 后、`proc_init()` 前调用 `sched_init()`。后者初始化 timer_list，令全局 rq 指向 __rq，将 max_time_slice 设为 MAX_TIME_SLICE，并通过 sched_class->init(rq) 初始化队列。选择 RR 时绑定 `&default_sched_class`；当前最终版本默认绑定 `&stride_sched_class`，通过编译宏切换其他策略。

**（5）进程调度流程图及 need_resched 的作用**

```mermaid
flowchart TD
    A[时钟中断] --> B[interrupt_handler: 设置下次事件并 ticks++]
    B --> C[sched_class_proc_tick]
    C --> D[当前调度类 proc_tick 或 idle 标记]
    D --> E{从用户态陷入且 need_resched?}
    E -- 否 --> F[继续返回或执行]
    E -- 是 --> G[schedule: 关本地中断并清除标记]
    H[主动 yield / wait / exit / idle] --> G
    G --> I{当前进程仍可运行?}
    I -- 是 --> J[enqueue: idle 除外]
    I -- 否 --> K[pick_next]
    J --> K
    K --> L{队列是否有进程?}
    L -- 是 --> M[dequeue 选中进程]
    L -- 否 --> N[选择 idleproc]
    M --> O[更新 runs; 必要时 proc_run]
    N --> O
    O --> P[切换上下文并恢复中断状态]
```

need_resched 只表示需要重新调度，不等价于立即保存或恢复寄存器。trap() 在处理完用户态陷阱后先检查 PF_EXITING，再检查 need_resched；主动 wait/exit 等也可以进入 schedule。正在运行的进程如果仍为 RUNNABLE，则先重新入队，否则不能重新入队。

**（6）算法切换机制**

实现新调度算法时只需要按 sched_class 定义提供五个操作、定义并声明调度类，再在 sched_init() 中选择该类。运行队列可根据策略使用不同内部结构。通用层的唤醒、trap、schedule 与 proc_run 不必了解算法细节。本实验使用三个编译宏切换 RR/FIFO/SJF，默认 Stride；切换后须清理并重新编译目标文件。

### 功能模块二：Round Robin 调度算法

**负责人**  2411846－鞠昀慧

#### 模块功能描述

**涉及文件** `kern/schedule/default_sched.c`、`default_sched.h`、`sched.h`、`proc.h`、`libs/list.h`。

**需要实现的函数**

```c
static void RR_init(struct run_queue *rq);
static void RR_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void RR_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *RR_pick_next(struct run_queue *rq);
static void RR_proc_tick(struct run_queue *rq, struct proc_struct *proc);
```

**功能说明与 SPEC**

使用循环双向链表维护就绪队列，队尾插入、队首选择；对无效时间片进行重置，时间片耗尽时请求重新调度。保持 rq、run_link、proc_num 一致，空队列返回 NULL，禁止重复入队。idleproc 由通用框架处理。

#### 最终提示词

```text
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
```

#### 实现说明

| 接口 | 核心操作 | 边界处理 |
| --- | --- | --- |
| RR_init | 初始化链表与队列计数 | 无效时间片上限恢复为 5 |
| RR_enqueue | list_add_before 插入队尾 | 断言拒绝重复入队；修复无效剩余时间片 |
| RR_dequeue | list_del_init 删除并恢复独立节点 | 核对所属队列和 proc_num |
| RR_pick_next | le2proc(list_next(...), run_link) | 空链表直接返回 NULL |
| RR_proc_tick | 递减 time_slice，耗尽时请求调度 | 不让时间片继续递减为负数 |

```c
list_add_before(&rq->run_list, &proc->run_link);
if (proc->time_slice <= 0 || proc->time_slice > rq->max_time_slice)
    proc->time_slice = rq->max_time_slice;
proc->rq = rq;
rq->proc_num++;
```

由于 run_list 为循环双向链表的哨兵，在哨兵前插入即在队尾插入。list_next 返回队首，list_del_init 删除后把节点恢复为独立状态。若进程主动 yield 时仍有剩余时间片，再次入队保留该时间片；耗尽才重新分配。

#### Lab5 与 Lab6 的同名函数比较

选择 `schedule()` 进行对比。Lab5 在全局 proc_list 中从当前位置之后寻找可运行进程，而 Lab6 先根据状态决定当前进程是否重新入队，再通过调度类的 pick_next、dequeue 获取下一进程。这一改动将队列管理和策略选择交给调度类。如果继续保留原扫描方法，Stride 即使正确计算了 stride 也无法影响实际选择，同时独立运行队列可能与进程状态脱节。

#### 实现迭代过程

**遇到的问题。** 独立评分测试可能以零初始化的 run_queue 调用 RR_init，若只依赖 sched_init 设置最大时间片，单元测试中的时间片将无法正常分配。重复入队也会破坏链表和计数。

**问题解决策略。** 在 RR_init 中为无效 max_time_slice 提供默认值，入队和出队使用断言及节点重置保证队列不变量。pick_next 不重复删除进程。

**最终结果。** 教师 RR Scheduler 测试通过；priority 实际运行结果为 `1 1 1 1 1`，详细数据见第五章。

#### RR 优缺点与拓展思考

RR 在固定可运行集合中提供较均等的 CPU 机会，队尾入队、队首选择和删除操作均为 O(1)，适合交互式任务。缺点是不区分优先级，短任务可能需要多次排队；时间片过小会增加上下文切换开销，过大则趋近 FIFO，响应变慢。本实验最大时间片为 5 tick，约 50 ms。

若让 AI 生成支持优先级的 RR，提示词应增加多级就绪队列、同级轮转、优先级动态更新以及老化或配额机制，避免低优先级进程长期饥饿。当前为单核实现；若扩展到多核，需进一步规定每 CPU 队列、队列锁、原子状态更新、跨核唤醒、任务迁移、负载均衡和 CPU 亲和性，不能简单增加 CPU 数量。

### 功能模块三：Stride Scheduling 调度算法

**负责人**  2411690－白诗雨

#### 模块功能描述

**涉及文件** `kern/schedule/default_sched_stride.c`、`sched.h`、`proc.h`、`libs/skew_heap.h`。

**需要实现的函数**

```c
static int proc_stride_comp_f(void *a, void *b);
static void stride_init(struct run_queue *rq);
static void stride_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void stride_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *stride_pick_next(struct run_queue *rq);
static void stride_proc_tick(struct run_queue *rq, struct proc_struct *proc);
```

**功能说明与 SPEC**

使用斜堆保存可运行进程，选取累计 stride 最小的进程，并按照 BIG_STRIDE / priority 增加 stride。正确处理空堆、零优先级、极大优先级、32 位环绕及时间片耗尽。出入队操作同步 rq、lab6_run_pool 和 proc_num。

#### 最终提示词

```text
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
```

#### 实现说明

| 接口 | 主要职责 |
| --- | --- |
| proc_stride_comp_f | 根据环绕差值比较两个 PCB 的累计 stride |
| stride_init | 初始化空斜堆、链表、计数及时间片上限 |
| stride_enqueue | 将斜堆节点插入优先队列并更新根和计数 |
| stride_dequeue | 移除指定节点、重置节点和队列归属 |
| stride_pick_next | 直接取得最小 stride 的根节点并更新累计值 |
| stride_proc_tick | 扣减剩余时间片并设置调度请求 |

关键比较代码为：

```c
int32_t diff = (int32_t)(p->lab6_stride - q->lab6_stride);
return diff < 0 ? -1 : diff > 0 ? 1 : 0;
```

步长计算为：

```c
uint32_t priority = proc->lab6_priority ? proc->lab6_priority : 1;
uint32_t pass = BIG_STRIDE / priority;
proc->lab6_stride += pass ? pass : 1;
```

优先级越高，步长越小，进程在被选中后累计值增长越慢，因而能更频繁地获得 CPU。斜堆直接访问根节点即可取得最小值；插入和删除通过合并维护堆结构，摊还复杂度通常为 O(log n)，不是每次扫描全部就绪进程。根节点 stride 更新后框架立即将其删除，不能在此期间再执行其他堆操作。lab6_set_priority() 将零权重转为 1；选择函数仍额外防御零权重及极大权重引起的零步长。

#### 实现迭代过程

**遇到的问题。** 直接返回 stride 差值不一定符合教师斜堆对 -1 的严格判断；直接以普通无符号数值比较会在溢出时选择错误的进程。新建进程从零开始也可能在已运行很久的队列中获得过多追赶机会。

**问题解决策略。** 规范比较器返回值，限制 BIG_STRIDE 并采用模减法。首次调度的新进程在堆非空时从堆根的累计值起步。此处理并不等价于完整的动态虚拟时间管理，长时间睡眠进程重新入队仍是进一步完善方向。

**最终结果。** 官方 Stride Scheduler 测试通过，宿主机 15000 次固定集合调度得到 1000、2000、3000、4000、5000 次，环绕测试通过。实际 priority 结果见第五章。

#### 思考题：调度次数与优先级成正比的原因

对固定、始终可运行的进程集合，设进程 i 的优先级为 w_i，每次被调度累计步长 p_i = BIG_STRIDE / w_i（忽略整数取整误差），调度 n_i 次后 S_i = S_i(0)+n_i p_i。算法每次选择最小 S_i，因此所有累计值保持在有界差值内。运行足够久后，n_i p_i 近似相等，故 n_i/n_j 约等于 w_i/w_j。如果各次分配的时间片长度相同且进程用完时间片，CPU 时间也近似与优先级成正比。主动让出、阻塞、有限测试时间、整数取整和启动过程会产生偏差。

#### 提问 1：如何证明 STRIDE_MAX − STRIDE_MIN ≤ PASS_MAX？

假设固定的可运行集合从相同 stride 开始。初始差值为零。若某轮调度前最大值和最小值之差不超过 PASS_MAX，选择最小值 m 的进程，将其增加 p，且 p≤PASS_MAX。其他值仍处于 [m,m+PASS_MAX]，更新后的值也处于该区间。因此新的最大值与最小值之差仍不超过 PASS_MAX，数学归纳法得证。该结论依赖初始有界和固定集合（或新加入进程满足相应边界条件）；长期休眠进程的动态加入需要更完整的虚拟时间管理，本实验实现不声称处理所有此类情况。

#### 提问 2：32 位无符号 stride 的 BIG_STRIDE 应取多少？

32 位无符号值范围 0 至 2^32-1，有符号差值的正数上界为 2^31-1。令 BIG_STRIDE=0x7FFFFFFF（2147483647），优先级至少为 1，则步长不超过此上界。当理论 stride 差的绝对值不超过该值时，无符号减法再解释为 int32_t 能正确判断顺序。例如 0x10 - 0xFFFFFFF0 的模 2^32 差为 32，所以 0x10 在环绕意义下更大。比较函数返回规范的 -1、0、1，而不是直接返回差值。

#### 调度类切换与提示词验收

在 sched_init 中绑定 stride_sched_class 即可启用 Stride，RR 则绑定 default_sched_class。源码提供 LAB6_USE_RR、LAB6_USE_FIFO、LAB6_USE_SJF 三个编译宏，未指定宏默认 Stride。切换后必须 clean 并重新编译，避免旧目标文件影响结果。斜堆插入、删除均通过返回新根维护队列，取最小值直接访问根。更新根 stride 后由 schedule 立即删除根，在两操作之间不能执行其他堆操作。

代码满足本实验规定的统一接口、权重计算、队列维护和有界溢出比较要求，并通过教师测试。比例关系的严格推导需要固定可运行集合及相同实际使用时间片的假设，不能根据单次 QEMU 结果断言所有动态负载下都精确公平。

### 基础实验实现迭代及兼容性修复

| 问题 | 实际现象或检查结果 | 处理方法 |
| --- | --- | --- |
| 前序代码依赖 | Lab6 有前序实验留空位置，COW 还需要异常及内核写入接口 | 迁移实际 Lab5 源码和 COW 依赖，保留 Lab6 调度框架 |
| RR 独立初始化 | 教师测试独立构造运行队列 | 无效 max_time_slice 恢复默认值 |
| Stride 比较器 | skew_heap_merge 只识别 comp(a,b)==-1 | 比较器规范返回 -1、0、1，增加环绕测试 |
| GCC 类型检查 | 首次 make grade 报 gmake build-priority failed | 进入临时评分目录显示编译诊断，定位 kmalloc.c 第 92 行 |
| 工具链差异 | 宿主机 Clang 不支持 GNU 汇编 LOCAL 宏 | 保留教师汇编约定，最终使用本地 GNU RISC-V 工具链完成评分 |

真实编译错误为：

```text
kern/mm/kmalloc.c:92:29: error: passing argument 1 of 'kva2page'
makes pointer from integer without a cast [-Wint-conversion]
```

通过 `/tmp/lab6_grade` 中的 `make build-priority V=` 定位错误后，在原项目文件修改：

```c
// 修改前
free_pages(kva2page(kva), 1 << order);
// 修改后
free_pages(kva2page((void *)kva), 1 << order);
```

kva 为整数型虚拟地址，kva2page 接收 void *。显式转换不改变地址含义，是非 TODO 区域的最小编译兼容性修复。重新执行 make grade 得到 60/60，没有通过修改评分标准解决问题。上述比较器及时间片初始化属于接口检查时规避的风险，不写成已经发生的 QEMU 故障。

### Challenge 1：其他基本调度算法（FIFO 与 SJF）

**负责人**  2411690－白诗雨

#### 模块功能描述

**涉及文件** `kern/schedule/challenge_sched.c`、`default_sched.h`、`sched.c`、`proc.h`、`proc.c`、`user/schedbench.c`、`validation/host_sched_test.c`。

**需要实现的主要函数**

```c
static void challenge_init(struct run_queue *rq);
static void challenge_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void challenge_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *fifo_pick_next(struct run_queue *rq);
static struct proc_struct *sjf_pick_next(struct run_queue *rq);
static void challenge_tick(struct run_queue *rq, struct proc_struct *proc);
```

**功能说明与 SPEC**

FIFO 和预测型 SJF 均采用非抢占式策略：时钟节拍记录 CPU burst，不因时间片耗尽强制抢占，进程退出、阻塞或主动让出时重新选择。FIFO 按就绪入队次序选择；SJF 选择预测 CPU burst 最短的进程，预测相同时保留入队顺序。通过统一负载和独立模型测试比较响应、周转和等待时间。

#### 最终提示词

```text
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
```

#### 实现说明

FIFO/SJF 共享链表初始化和出入队操作。FIFO 选择队首；SJF 遍历就绪链表比较 challenge_estimate，严格小于才更新最优候选，从而使预测值相同的进程保持先入队优先。两个策略的 tick 只增加 challenge_burst，不主动设置 need_resched。

预测采用：

```c
uint64_t sum = (uint64_t)proc->challenge_estimate + proc->challenge_burst;
proc->challenge_estimate = (uint32_t)((sum + 1) / 2);
proc->challenge_burst = 0;
```

这表示历史预测与上次观测各占一半，并向上取整。它并不能提前知道真实任务长度。SJF 扫描的时间复杂度为 O(n)，FIFO 选择队首为 O(1)。

| 策略 | 选择方式 | 抢占属性 | 适用场景与局限 |
| --- | --- | --- | --- |
| FIFO | 最先进入就绪队列 | 非抢占 | 简单批处理；长任务可能阻塞后续短任务 |
| SJF | 最短预测 burst | 非抢占 | 追求较短平均等待/周转；依赖预测，长任务可能饥饿 |
| RR | 队首轮转 | 时间片抢占 | 交互式、机会均等；时间片大小影响开销 |
| Stride | 最小累计 stride | 时间片抢占 | 按权重分配 CPU；依赖累计值与队列一致性 |

#### 实现迭代过程

初始设计中，SJF 需要解决内核无法预知下一段计算长度的问题，因此采用历史 burst 预测，而非通过 PID 或测试程序的预设工作量作弊。为区分理论性能与真实运行，设计了同时到达的宿主机模型，以及包含主动 yield、进程创建和 COW 的 QEMU 实际负载。四类调度器均在本地完成运行，具体数据见第五章。

## 五、测试与验证

### 5.1 普通编译、启动及课程评分

```bash
make clean
make grade 2>&1 | tee grade.log
```

第一次执行因 kmalloc.c 类型转换失败，修复后重新评分：

```text
lab6 injection complete
priority: (3.8s)
  -RR Scheduler: OK
  -Stride Scheduler: OK
  -check output: OK
Total Score: 60/60
```

![官方评分 60/60](figures/01_grade.png)

> 图 1　官方 RR、Stride 和 priority 输出检查均通过，最终评分 60/60。

### 5.2 RR 与 Stride 的 priority 专项运行

分别选择 RR 与默认 Stride：

```bash
make clean
make DEFS=-DLAB6_USE_RR qemu 2>&1 | tee rr-qemu.log
make clean
make qemu 2>&1 | tee stride-qemu.log
```

`priority.c` 首先将父进程优先级设为 6，创建五个子进程，子进程优先级依次为 1–5。各子进程重复计算，每累加 4000 次检查系统时间，超过 MAX_TIME=2000 ms 后退出；父进程通过 waitpid 取得累计计数，最后按第一个子进程的结果计算近似整数比例。有限测量窗口中不同进程开始执行及设置权重的时刻可能不同，acc 只是 CPU 执行量的近似指标。

五个进程优先级按 PID 3 至 7 对应 1 至 5。

| PID | 优先级 | RR acc | Stride 第一次 acc | Stride 第二次 acc | 第二次占比 | 理论占比 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 3 | 1 | 492000 | 244000 | 196000 | 8.1% | 6.7% |
| 4 | 2 | 476000 | 352000 | 364000 | 15.0% | 13.3% |
| 5 | 3 | 480000 | 556000 | 492000 | 20.3% | 20.0% |
| 6 | 4 | 488000 | 732000 | 616000 | 25.5% | 26.7% |
| 7 | 5 | 420000 | 492000 | 752000 | 31.1% | 33.3% |

RR 输出 `sched result: 1 1 1 1 1`，各进程累计执行次数较接近。Stride 第一次输出 `1 1 2 3 2`，存在明显波动；第二次输出 `1 2 3 3 4`，acc 随优先级单调增加，占比与理论比例最大偏差约 2.3 个百分点（按未四舍五入数据约 2.26）。`acc` 是循环累计计数，并非直接测得的 CPU 时间；`sched result` 是以第一个子进程计数为基准计算并近似四舍五入后的整数比例。结合宿主机固定集合的 15000 次调度实验，可验证比例调度的基本规律，但不宣称每次 QEMU 运行都严格满足权重比例。两种算法均正常完成用户进程退出及内存检查。

![RR priority 实测](figures/02_rr_priority.png)

> 图 2　RR 实测各进程累计执行次数接近，比例为 1:1:1:1:1。

![Stride 第一次实测](figures/03_stride_trial1.png)

> 图 3　Stride 第一次实测存在波动，保留原始结果。

![Stride 第二次实测](figures/04_stride_trial2.png)

> 图 4　Stride 第二次实测累计执行次数随优先级递增。

### 5.3 宿主机调度器专项测试

```bash
sh validation/run_host_tests.sh
```

该测试直接调用实际调度类接口，不启动 RISC-V 客户机。已保存的 `validation/host_test.log` 记录如下：

```text
[Test RR Scheduler] PASS
[Test Stride Scheduler] PASS
Stride dispatches: 1000 2000 3000 4000 5000
Stride wraparound PASS
RR_scheduler ordering PASS
FIFO_scheduler ordering PASS
SJF_scheduler ordering PASS
```

五个始终可运行进程分别使用权重 1、2、3、4、5，15000 次调度的份额恰好与权重成比例。环绕测试验证有界的 32 位差值比较。该结果与 QEMU 实测相互补充，但不能替代本地官方评分。

### 5.4 Challenge 1：宿主机定量模型对比

四个任务同时到达，CPU 服务时间分别为 12、2、6、4 tick，RR/Stride 时间片为 5 tick，Stride 权重相等，SJF 输入准确的服务时间估计以展示理想情况。宿主机直接调用实际调度类接口。指标均为四任务平均值，未计入上下文切换成本。

| 策略 | 平均等待/tick | 平均响应/tick | 平均周转/tick | 总耗时/tick |
| --- | ---: | ---: | ---: | ---: |
| FIFO | 11.50 | 11.50 | 17.50 | 24 |
| SJF | 5.00 | 5.00 | 11.00 | 24 |
| RR | 11.25 | 6.00 | 17.25 | 24 |
| Stride | 9.25 | 6.00 | 15.25 | 24 |

FIFO 首个长作业导致后续短作业等待；理想 SJF 优先完成短作业；RR 改善首次响应；等权 Stride 的具体顺序受斜堆同值处理影响。这是确定性模型的结果，而非真实机器性能。

### 5.5 Challenge 1：四种调度器 QEMU 实测

**运行命令**

```bash
make clean
make DEFS='-DLAB6_USE_FIFO -DTEST=schedbench -DTESTSTART=_binary_obj___user_schedbench_out_start -DTESTSIZE=_binary_obj___user_schedbench_out_size' qemu 2>&1 | tee fifo-bench.log
make clean
make DEFS='-DLAB6_USE_SJF -DTEST=schedbench -DTESTSTART=_binary_obj___user_schedbench_out_start -DTESTSIZE=_binary_obj___user_schedbench_out_size' qemu 2>&1 | tee sjf-bench.log
make clean
make DEFS='-DLAB6_USE_RR -DTEST=schedbench -DTESTSTART=_binary_obj___user_schedbench_out_start -DTESTSIZE=_binary_obj___user_schedbench_out_size' qemu 2>&1 | tee rr-bench.log
make clean
make DEFS='-DTEST=schedbench -DTESTSTART=_binary_obj___user_schedbench_out_start -DTESTSIZE=_binary_obj___user_schedbench_out_size' qemu 2>&1 | tee stride-bench.log
```

**测试负载及指标定义**

测试程序 `user/schedbench.c` 创建四个子进程，循环次数分别为 6000000、1000000、3000000、2000000，每个进程执行三段计算，在前两段之后主动 yield。首次响应时间为首次执行时间减去创建前记录的时刻，周转时间为结束时间减去该时刻，finish 是相对整个测试开始的结束时间。四种调度器使用相同代码；每次切换前清理构建产物。测试中的主动让出会使非抢占式 FIFO/SJF 在段间重新调度，因此不能将该负载等同于四个一次执行到底的作业。SJF 初始预测相同，随后依靠实际 burst 更新预测，并非预知作业长度。

| 调度器 | Job | 响应/ms | 周转/ms | 完成时刻/ms |
| --- | ---: | ---: | ---: | ---: |
| FIFO | 0 | 40 | 200 | 200 |
| FIFO | 1 | 60 | 190 | 200 |
| FIFO | 2 | 50 | 210 | 230 |
| FIFO | 3 | 60 | 210 | 240 |
| SJF | 0 | 40 | 130 | 130 |
| SJF | 1 | 120 | 140 | 150 |
| SJF | 2 | 130 | 180 | 200 |
| SJF | 3 | 180 | 210 | 240 |
| RR | 0 | 40 | 230 | 230 |
| RR | 1 | 60 | 160 | 170 |
| RR | 2 | 50 | 220 | 240 |
| RR | 3 | 60 | 170 | 200 |
| Stride | 0 | 70 | 240 | 240 |
| Stride | 1 | 50 | 180 | 190 |
| Stride | 2 | 30 | 140 | 160 |
| Stride | 3 | 10 | 170 | 200 |

| 调度策略 | 平均响应/ms | 平均周转/ms | 总耗时/ms |
| --- | ---: | ---: | ---: |
| FIFO | 52.5 | 202.5 | 240 |
| SJF | 117.5 | 165 | 240 |
| RR | 52.5 | 195 | 240 |
| Stride | 40 | 182.5 | 240 |

FIFO 与 Stride 程序输出的平均周转时间分别为 202 和 182 ms，原因是整数除法截断，表中采用各任务原始数据求得的平均值。SJF 相比 FIFO 的平均周转时间降低约 18.5%，但平均响应时间增加；Stride 在本次负载中平均响应时间最短。四种策略总耗时均为 240 ms。RR 和 FIFO 的平均响应时间恰好相同，不代表一般情况下总是相同。Stride 测试中的子进程使用默认权重，权重差异另由 priority.c 验证。上述数据为单次测试，时钟粒度、创建开销、主动 yield 和 COW 日志都会影响结果，不将其推广为普遍性能排名。未直接测量纯就绪队列等待时间，不以周转减响应替代等待时间。

![FIFO 性能测试](figures/05_fifo_bench.png)

> 图 5　FIFO 四个任务均正常退出，平均周转时间输出为 202 ms。

![SJF 性能测试](figures/06_sjf_bench.png)

> 图 6　SJF 平均周转时间输出为 165 ms。

![RR 性能测试](figures/07_rr_bench.png)

> 图 7　RR 平均周转时间输出为 195 ms。

![Stride 性能测试](figures/08_stride_bench.png)

> 图 8　Stride 平均周转时间输出为 182 ms。

![四种调度类名称确认](figures/09_scheduler_check.png)

> 图 9　日志确认四次运行分别使用 FIFO、SJF、RR、Stride。

四次运行均输出 `all user-mode processes have quit.` 和 `init check memory pass.`，日志中调度类名称与预期一致。宿主机模型额外覆盖同时到达且无主动让出的情形，与真实 QEMU 混合 burst 测试互相补充。

**指标的定量解释。** 响应时间反映任务从创建前记录时刻到首次获得执行的延迟，周转时间反映从该时刻到任务完成的总时间。两者不能简单相减得到纯就绪等待时间，因为任务还包含实际执行和主动让出。SJF 在这组实际数据中平均周转时间减少 37.5 ms，约 18.5%，但响应时间增加 65 ms；Stride 的平均响应为 40 ms，比 RR 的 52.5 ms 低约 23.8%。四次总耗时相同，且时间测量以 10 ms 为粒度，不能据此宣称算法切换开销完全相同。

### 5.6 调度类切换确认及前序功能观察

执行 `grep "sched class:" fifo-bench.log sjf-bench.log rr-bench.log stride-bench.log` 确认四种调度类实际生效（图 9）。测试截图同时出现 COW SHARE、COPY、REUSE，分别反映共享页建立、写入复制、单引用恢复权限；说明本次运行中前序 COW 路径仍被实际调用。所有测试结束均出现 `all user-mode processes have quit.` 与 `init check memory pass.`，表明测试中的进程退出和内存回收检查完成，但不替代对 Lab5 所有 COW 专项场景的独立回归测试。

## 六、实验总结与收获

### 对操作系统的理解

Lab6 将前序实验的进程创建、陷阱处理与上下文切换组织为统一调度框架。调度策略不直接负责保存 CPU 现场，时钟中断也不直接决定下一个进程，而是通过函数指针接口和 need_resched 标志协同完成。RR 的公平是相近的运行机会，Stride 的公平是按权重分配份额；SJF 与 FIFO 体现响应时间、周转时间及实现开销之间的不同取舍。

**本实验的重要知识点及其与 OS 原理的联系**

| 实验知识点 | 对应 OS 原理及关系 |
| --- | --- |
| PCB 的 state、need_resched、context | 进程状态、调度请求与上下文保存；RUNNABLE 在本实现同时包含正在运行和等待运行状态 |
| trap、proc_run、switch_to | 中断响应、特权级转换与上下文切换；trapframe 保存被中断状态，context 保存内核切换所需寄存器 |
| run_queue、sched_class | 就绪队列和机制策略分离；框架通过函数指针实现策略替换 |
| RR 时间片 | 抢占式调度、响应时间、公平性、调度开销 |
| Stride、优先级、斜堆 | 比例份额调度、虚拟累计值与优先队列，区别于固定优先级总是优先执行 |
| FIFO、SJF | 非抢占式调度、护航效应、平均等待时间、CPU burst 预测 |
| COW 与地址空间切换 | 进程内存隔离、写时复制和页表管理，属于前序实验基础而非调度策略 |

**OS 原理中重要但本实验尚未完整涉及的内容**

- 多核调度、每 CPU 运行队列、跨核唤醒、负载均衡、CPU 亲和性及任务迁移。
- 实时调度（如 EDF、RM）、截止时间和可调度性分析，以及优先级反转与优先级继承。
- 更复杂的 I/O 密集型负载、交互进程动态优先级、睡眠进程的完整虚拟时间管理及长期饥饿保护。
- Linux 的 CFS 及更新的公平调度机制、NUMA 拓扑和调度域；Challenge 2 本次未实现。
- 多轮统计、上下文切换成本的独立测量及更大规模压力测试；本次 QEMU 性能结果主要验证功能和相对现象。

### AI 协作开发的经验

本次实验采用先读接口、再写 SPEC、生成候选代码、检查源码和实际运行的流程。前序实现优先从已有 Lab5 代码迁移，而不是让 AI 重新生成全部内存管理逻辑。RR 的独立初始化和 Stride 的比较函数说明，仅知道算法原理不足以保证实现符合教师提供的数据结构接口。首次本地评分失败时，通过临时评分目录的详细编译输出定位了 kmalloc.c，而不是盲目改动已实现的调度算法。

验证分为宿主机固定集合及环绕测试、官方评分、QEMU 实际运行三层。宿主机模型适合验证确定性的调度规则，官方评分检查课程要求，真实运行则反映进程创建、COW 和测量窗口等因素的影响。AI 生成的报告和代码必须以实际测试数据为准，特别是不能只保留理想比例或把模型结果当成真实运行结果。

### 实验结论

本次实验在已完成的 Lab2–5 基础上，实现了调度器框架的准备、PCB 调度字段初始化和时钟节拍转发，完成了 RR 与 Stride 两种调度算法。官方 make grade 最终得到 60/60，RR 实测输出 1:1:1:1:1；Stride 两次 QEMU 测试存在波动，第二次累计执行次数按优先级递增，与理论份额的最大偏差约 2.3 个百分点。宿主机 15000 次固定集合调度进一步验证了 1:2:3:4:5 的调度次数比例和环绕处理。

Challenge 1 新增 FIFO 与基于 CPU burst 预测的 SJF，在相同 schedbench 工作负载下完成四种调度类的实际运行。SJF 平均周转时间为 165 ms，Stride 平均响应时间为 40 ms，分别在本次测量中最短；四次总耗时均为 240 ms。所有测试均正常完成用户进程退出并通过内存检查。由此理解了调度器的机制与策略分离、权重公平、响应时间和周转时间之间的关系，也进一步掌握了结合源码、评分与运行日志进行操作系统调试的方法。