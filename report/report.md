# 操作系统实验报告

## 实验基本信息

| 项目 | 内容 |
| --- | --- |
| 实验名称 | Lab5：用户程序、系统调用与写时复制 |
| 小组成员 | 2411564－刘欣怡、2411846－鞠昀慧、2411690－白诗雨 |
| **完成日期** | 2026-12-01 |

### 小组分工

本次实验按照四个基础功能模块、双重 GDB 分支任务及 COW Challenge 组织分工，具体的代码工作和报告任务如下。

| 成员 | 实验与代码工作 |
| --- | --- |
| 刘欣怡 | 功能一。检查系统调用分发、参数传递与用户态陷阱返回。 |
| 鞠昀慧 | 功能二、功能三。核对 ELF 装载、用户地址空间创建及进程复制。 |
| 白诗雨 | 功能四。核对退出、等待、让出与终止流程；完成双重 GDB、COW 专项测试及评分复测，整理日志。 |

| 成员 | 负责的报告部分 |
| --- | --- |
| 刘欣怡 | 系统调用的 SPEC 与 Prompt、陷阱入口与返回分析。 |
| 鞠昀慧 | 用户程序装载与进程复制的 SPEC 与 Prompt、程序预加载思考题。 |
| 白诗雨 | 进程控制的 SPEC 与 Prompt、双重 GDB、COW Challenge、调试记录与评分结果。 |
| 三人共同 | 对照实验要求核对代码、报告与实验结果。 |

## 一、实验目的

1. 在 Lab2 物理内存管理、Lab3 中断异常、Lab4 内核线程管理的基础上，实现独立用户地址空间及用户程序运行。
2. 掌握 RISC-V U/S 特权级切换、系统调用 ABI、陷阱帧恢复和用户指针检查。
3. 理解 ELF 装载、VMA、Sv39 页表与用户栈的关系。
4. 实现 fork、exec、exit、wait、yield、kill 等进程生命周期操作，验证资源回收。
5. 使用宿主机和客户机双重 GDB，跟踪 QEMU 的 ecall、sret 翻译及执行过程。
6. 实现 COW 延迟复制、单引用优化和权限保护，并以专项测试验证其行为。

## 二、实验环境与 AI 工具

### 2.1 运行环境

| 项目 | 配置 |
| --- | --- |
| 开发环境 | Windows + WSL Ubuntu |
| 模拟平台 | QEMU virt，RV64，128 MiB RAM（设备树记录） |
| 模拟器 | QEMU 4.1.1，OpenSBI v0.4 |
| 工具链 | riscv64-unknown-elf-，GCC 16.1.0 |
| 构建工具 | GNU Make 4.3 |
| 分页与特权级 | Sv39，U/S 模式 |
| 调试 | RISC-V GDB、宿主机 GDB、带符号的 QEMU |
| 基础实验版本 | Lab5 普通 fork 实现 |
| 扩展实验版本 | Lab5 COW 写时复制实现 |
| 构建与验证 | GNU Make、课程评分及 COW 专项测试 |

### 2.2 AI 工具与模型

| 成员 | AI编程工具 | 底层模型记录 |
| --- | --- | --- |
| 刘欣怡 | Claude Code | GPT-6 |
| 鞠昀慧 | ChatGPT | GPT-6.1 |
| 白诗雨 | ChatGPT | GPT-6.2 |

## 三、实验整体逻辑分析

### 3.1 本章节的逻辑主线

Lab4 已实现 PCB、内核栈、线程首次运行和上下文切换。本实验进一步为用户进程建立独立 mm 和页表，通过 ELF 装载构造可执行映像，并使用 trapframe 将执行流交给 U 态。用户程序不能直接执行特权操作，通过 ecall 请求内核服务。内核执行系统调用后恢复现场，并通过 sret 返回用户程序。

基础版本的普通 fork 复制用户页，父子进程各自拥有独立地址空间；退出时释放地址空间引用，父进程通过 wait 回收剩余 PCB 与内核栈。Challenge 在此基础上将立即复制改为按需复制，不改变用户程序可见的 fork 语义。

### 3.2 功能的逐步实现

1. **建立系统调用与异常返回机制。** 通过 `ecall` 进入内核，保存用户现场，检查调用号并分发服务，最终恢复现场并执行 `sret`。
2. **创建首个用户进程。** 从 `init_main()` 进入 `user_main()`，装载嵌入内核的 ELF，构造独立用户页表、用户栈及初始陷阱帧。
3. **复制用户进程。** 普通 fork 复制 VMA 与有效用户页，设置子进程返回值为 0；父进程返回子 PID。
4. **完善进程控制及回收。** 退出时释放地址空间，等待时回收僵尸进程；让出与终止请求通过调度和陷阱返回路径处理。
5. **完成分支与扩展任务。** 双重 GDB 跟踪 QEMU 的 ecall/sret 实现；COW 将立即复制改为按需复制，并验证权限与引用计数。

### 3.3 实现顺序与实际执行顺序

**（1）内核初始化与 initproc 首次运行**

```text
kern_init
  ├─ pmm_init → 物理内存与页表初始化
  ├─ idt_init → 陷阱入口初始化
  ├─ vmm_init → 虚拟内存管理初始化
  ├─ proc_init → 创建 idleproc 与 initproc
  └─ clock_init / intr_enable → cpu_idle → schedule → proc_run → switch_to
       → forkret → forkrets → __trapret → sret
       → kernel_thread_entry → init_main
```

**（2）创建并运行首个用户程序**

```text
init_main → kernel_thread(user_main) → do_fork
  → 创建并唤醒新内核线程
  → init_main 调用 do_wait，等待并触发调度
  → schedule → proc_run → switch_to
  → forkret → forkrets → __trapret → sret
  → kernel_thread_entry → user_main
  → kernel_execve → do_execve → load_icode
  → kernel_execve 搬运新 trapframe → forkrets
  → __trapret → sret → 用户程序（U 态）
```

**（3）系统调用的进入与返回**

```text
用户程序（U 态）→ ecall → __alltraps → SAVE_ALL
  → trap → exception_handler → syscall → sys_* → do_*（如有）
  → trap 返回（必要时调度）→ __trapret → RESTORE_ALL
  → sret → 用户程序（U 态）
```

上述第三条路径以正常返回的系统调用为例；exit 不返回原用户调用点，成功的 exec 从新映像入口执行。

exec 成功后替换当前进程映像，不产生新 PID；fork 创建新进程，父进程得到子 PID，子进程得到 0。exit 与 wait 共同完成两阶段回收。

## 四、实验内容与实现

### 功能模块一：系统调用与用户态陷阱返回

**负责人**  2411564－刘欣怡

#### 模块功能描述

**涉及文件**  `kern/trap/trap.c`、`kern/trap/trapentry.S`、`kern/syscall/syscall.c`、`user/libs/syscall.c`（接口分析）。

**需要实现的函数**

```c
void exception_handler(struct trapframe *tf);
void syscall(void);
static int sys_exit(uint64_t arg[]);
static int sys_fork(uint64_t arg[]);
static int sys_wait(uint64_t arg[]);
static int sys_exec(uint64_t arg[]);
static int sys_yield(uint64_t arg[]);
static int sys_kill(uint64_t arg[]);
static int sys_getpid(uint64_t arg[]);
static int sys_putc(uint64_t arg[]);
static int sys_pgdir(uint64_t arg[]);
```

**功能说明与 SPEC**

用户库以 a0 保存系统调用号，a1～a5 保存参数，执行 ecall。内核识别 `CAUSE_USER_ECALL`，将 `tf->epc` 增加 4，再调用分发函数 `syscall()`。分发前检查编号和函数表，合法调用进入相应 `sys_*`，返回值写回 `tf->gpr.a0`。非法参数应返回错误，非法用户访问应终止用户进程，不能让内核因错误用户指针崩溃。

| 系统调用 | 内核处理职责 |
| --- | --- |
| exit、fork、wait、exec | 退出、复制、等待、替换程序映像 |
| yield、kill | 主动让出 CPU、请求终止目标进程 |
| getpid、putc、pgdir | 获取 PID、输出字符、展示页表 |

#### 最终提示词

````text
[PROMPT]
实现 uCore RISC-V Lab5 的系统调用与用户态陷阱返回。填写 kern/syscall/syscall.c、kern/trap/trap.c 中 Lab5 function1 对应区域，并按指导书扩展 kern/trap/trapentry.S 的 RESTORE_ALL。继承 Lab3 的陷阱处理与 Lab4 的进程结构，保留实验标记、用户库 ABI、已有测试及评分脚本。将系统调用分发、异常分类和现场恢复分开实现。

[RELY]
数据结构和宏：struct trapframe、struct pushregs、current、SYS_exit、SYS_fork、SYS_wait、SYS_exec、SYS_yield、SYS_kill、SYS_getpid、SYS_putc、SYS_pgdir、NUM_SYSCALLS、E_INVAL、E_KILLED、CAUSE_USER_ECALL、SSTATUS_SPP、SSTATUS_SIE、SSTATUS_SPIE、REGBYTES。
已有函数：do_exit()、do_fork()、do_wait()、do_execve()、do_yield()、do_kill()、cputchar()、print_pgdir()、trap_in_kernel()、print_trapframe()、schedule()。
汇编与 CSR：SAVE_ALL、RESTORE_ALL、__alltraps、__trapret、forkrets、sscratch、sstatus、sepc、scause、stval、sret；沿用 36 个 RV64 字的陷阱帧布局。

[GUARANTEE]
- 实现 void exception_handler(struct trapframe *tf) 和 void syscall(void)。
- 实现 static int sys_exit(uint64_t arg[])、sys_fork(uint64_t arg[])、sys_wait(uint64_t arg[])、sys_exec(uint64_t arg[])、sys_yield(uint64_t arg[])、sys_kill(uint64_t arg[])、sys_getpid(uint64_t arg[])、sys_putc(uint64_t arg[])、sys_pgdir(uint64_t arg[])，各包装函数返回 int。
- 扩展 RESTORE_ALL，使内核线程和用户进程均可恢复现场，并保持原有陷阱帧偏移与入口约定。

[SPECIFICATION]
- exception_handler()：仅在 CAUSE_USER_ECALL 时将 tf->epc 增加 4，再调用 syscall()。基础版本中无法处理的用户异常打印现场并以 -E_KILLED 终止用户进程；无法处理的内核异常进入 panic。不能把所有异常都当成 ecall 或统一推进 EPC；后续 COW 缺页成功处理后需要重试原指令。
- syscall()：从 current->tf->gpr.a0 读取调用号，从 a1～a5 组装 uint64_t 参数数组。先检查编号小于 NUM_SYSCALLS，再检查对应函数指针非空，非法编号返回 -E_INVAL。将合法调用的返回值写入陷阱帧 a0，不使用宿主机或 Linux 的系统调用编号代替课程 ABI。
- sys_exit() 将 arg[0] 转换为退出码并交给 do_exit()；sys_fork() 将当前用户 sp 与 trapframe 传入 do_fork(0, ...)，由进程复制逻辑建立子进程返回现场。sys_wait() 将 PID 与退出码指针交给 do_wait()；sys_exec() 按名称地址、长度、ELF 地址、大小的顺序调用 do_execve()。用户指针由实际访问它的进程管理路径校验。
- sys_yield()、sys_kill() 分别调用 do_yield()、do_kill()；sys_getpid() 返回 current->pid；sys_putc() 输出 arg[0] 对应字符并返回 0；sys_pgdir() 调用 print_pgdir() 后返回 0。
- SAVE_ALL 与 RESTORE_ALL：保留通用寄存器及 CSR 的原有布局。进入内核后 sscratch 置零以区分嵌套内核陷阱。返回时先读取保存的 status 和 epc，清除 SIE，依据 SPP 分支：返回 U 态时将 sscratch 设置为陷阱帧上方的内核栈顶；返回 S 态时置零。恢复 sstatus、sepc 以及其他通用寄存器，最后恢复 sp，再执行 sret。不得提前启用中断或破坏尚未恢复的栈现场。
- trap() 的衔接：保留 current->tf 的保存与恢复机制，使 syscall() 操作本次陷阱帧；在用户态返回路径检查退出和调度请求。验收时检查 hello、badarg、softint 等课程用例，并通过双重 GDB 验证 ecall 返回地址、a0 返回值及 U/S 特权级变化。
````

#### 实现迭代过程

**遇到的问题。** 系统调用完成后必须跳过 ecall，但其他异常不能统一推进 EPC；用户态返回还需要恢复独立用户栈。

**问题解决策略。** 明确 a0～a5 的 ABI、EPC 更新条件、SPP 与 sscratch 的约定；使用双重 GDB 核对返回地址。

**最终结果。** hello、badarg 等课程测试通过，双重 GDB 观测到 U→S→U。

#### 实现说明

`SAVE_ALL` 保存通用寄存器及 sstatus、sepc、scause、stval 对应现场。U 态进入内核时使用 `csrrw sp, sscratch, sp` 交换栈指针；S 态陷阱按内核栈路径处理。`trap()` 暂存原 `current->tf`，令其指向本次陷阱帧，使系统调用能访问用户参数。处理结束后恢复旧指针，并检查退出及调度请求。

`RESTORE_ALL` 根据 SPP 判断返回目标，恢复寄存器和 CSR，最后由 `sret` 完成特权级切换。系统调用的 EPC 前移是为了跳过已完成的 ecall，而 COW 写入异常必须保留 EPC，以便重新执行原写入指令。

### 功能模块二：第一个用户程序的创建与装载

**负责人**  2411846－鞠昀慧

#### 模块功能描述

**涉及文件**  `kern/process/proc.c`、Makefile、ELF 及内存管理相关头文件。

**需要实现的函数**

```c
static int init_main(void *arg);
static int user_main(void *arg);
static int kernel_execve(const char *name, unsigned char *binary, size_t size);
int do_execve(const char *name, size_t len, unsigned char *binary, size_t size);
static int load_icode(const unsigned char *binary, size_t size);
int do_wait(int pid, int *code_store);
```

**功能说明与 SPEC**

`init_main()` 创建运行 `user_main()` 的内核线程；`kernel_execve()` 选择嵌入内核的 ELF 映像，通过 `do_execve()`、`load_icode()` 创建用户地址空间。对 ELF 头和可装载段执行范围检查，按段权限建立 VMA 和页表，将文件数据复制到物理页，清零 BSS，建立用户栈及保护区。装载完成后设置用户入口、用户 SP 和返回特权级。父进程通过等待回收子进程。

#### 最终提示词

````text
[PROMPT]
实现 uCore RISC-V Lab5 第一个用户程序的创建与装载，填写 kern/process/proc.c 中 Lab5 function2 对应区域。继承 Lab4 的 kernel_thread()、进程调度和 Sv39 页表操作，使用教师提供的嵌入 ELF 符号与 TEST 构建方式，不额外引入文件系统。保留函数接口、实验标记和课程测试，重点确保 ELF 检查、用户栈建立、地址空间替换及首次返回用户态的正确性。

[RELY]
数据结构与宏：struct proc_struct、struct mm_struct、struct vma_struct、struct elfhdr、struct proghdr、struct trapframe、ELF_MAGIC、ELF_PT_LOAD、ELF_PF_R/W/X、VM_READ、VM_WRITE、VM_EXEC、VM_STACK、PTE_U/R/W/X、PGSIZE、USTACKTOP、USTACKSIZE、USER_ACCESS、SSTATUS_SPIE、SSTATUS_SUM、PROC_NAME_LEN、E_INVAL_ELF、E_NO_MEM、E_INVAL。
已有函数：kernel_thread()、mm_create()、setup_pgdir()、mm_map()、find_vma()、get_page()、pgdir_alloc_page()、page_insert()、page2kva()、activate_pgdir()、mm_count_inc/dec()、exit_mmap()、put_pgdir()、mm_destroy()、proc_user_mem_check()、set_proc_name()、nr_free_pages()、sbi_shutdown()。
构建及汇编入口：KERNEL_EXECVE、KERNEL_EXECVE2、TEST、TESTSTART、TESTSIZE、forkrets、__trapret、sret。

[GUARANTEE]
- 实现 static int init_main(void *arg)、static int user_main(void *arg)。
- 实现 static int kernel_execve(const char *name, unsigned char *binary, size_t size)。
- 实现 int do_execve(const char *name, size_t len, unsigned char *binary, size_t size)。
- 实现 static int load_icode(const unsigned char *binary, size_t size) 和 int do_wait(int pid, int *code_store)，等待回收的详细规范见功能四。

[SPECIFICATION]
- init_main()：记录创建用户进程前的空闲物理页数，通过 kernel_thread(user_main, NULL, 0) 创建执行流。创建失败报告错误；成功后循环 do_wait(0, NULL) 回收所有子进程（包括收养的孤儿）。核对剩余进程数、子链表和空闲页数，输出回收检查结果并关闭模拟器。
- user_main()：根据 TEST 构建宏选择对应的嵌入 ELF；未指定测试时使用 hello。通过 KERNEL_EXECVE 或 KERNEL_EXECVE2 获取映像起始地址与长度，不把 ELF 文件字节直接当作用户入口执行。
- do_execve()：限制进程名长度，校验名称与二进制映像的用户访问范围、溢出及实际页表权限；内核线程传入内核地址时沿用内核地址检查。先复制名称到内核局部缓冲区，再装载新映像，成功后设置名称。失败返回错误并保留原地址空间，不额外创建 PID。
- load_icode() 的 ELF 校验：先检查文件长度足以容纳 ELF 头，再核对魔数、64 位小端格式、RISC-V 机器类型、程序头大小及程序头表边界。使用减法形式检查长度，避免偏移与大小相加溢出。仅装载 ELF_PT_LOAD，拒绝 filesz 大于 memsz、文件范围越界、用户虚拟地址越界或侵入用户栈区域的段；入口必须落在可执行装载段内。
- load_icode() 的段映射：创建 mm 和独立页表。将 ELF R/W/X 转换为 VMA 与 PTE 权限，置 U，W 必须配合 R；逐页建立映射。相邻 ELF 段共享边界页时复用已有物理页并合并对应权限，不重复分配。新分配页先清零，按页内偏移复制文件有效字节，将 filesz 到 memsz 的区间清零，保证 BSS 和非页对齐段正确。
- load_icode() 的用户栈：在 [USTACKTOP-USTACKSIZE, USTACKTOP) 建立 VM_READ|VM_WRITE|VM_STACK 区域，最低一页不映射，其余页分配并清零，设置 PTE_U|PTE_R|PTE_W，用户 sp 初始化为 USTACKTOP。
- load_icode() 的提交与清理：新映像完整建立后再更新 current->mm 和 pgdir，增加新 mm 引用、激活页表并执行 fence.i；旧 mm 引用减至零才撤销映射及回收页表。失败时按已分配资源执行 exit_mmap()、put_pgdir()、mm_destroy()，不得提前破坏旧映像。清零新 trapframe，设置 epc 为 ELF 入口、sp 为用户栈顶、status 为 SPIE|SUM（SPP 与 SIE 清零）。
- kernel_execve()：使用临时 trapframe 调用 do_execve()。成功后关闭中断，切离仍在使用的内核 C 栈，再将现场搬运到内核栈顶部；源与目标可能重叠时采用从高地址向低地址复制。按恢复入口约定进入陷阱返回，使 sret 转入 U 态。失败时恢复原陷阱帧指针并返回错误。
- 验收：hello 正常输出，testbss 验证零初始化，pgdir 展示用户映射，非法访问用例保持保护效果；所有用户进程退出后 init 的内存检查通过。
````

#### 实现迭代过程

**遇到的问题。** 首个用户程序装载涉及 ELF 数据边界、用户页表与仍在使用的内核栈，需避免初始陷阱帧覆盖活动现场。

**问题解决策略。** 检查段权限、BSS 清零、栈映射和返回现场；采用临时陷阱帧并在切离活动 C 栈后完成搬运。

**最终结果。** hello、testbss 与 pgdir 测试通过。

#### 实现说明

`load_icode()` 将逻辑地址区域与实际物理页映射分别交给 VMA 和页表管理模块。ELF 文件中 `filesz` 表示文件中已有的数据长度，`memsz` 表示段在内存中的大小，两者的差额需要清零。用户栈与内核栈是两套不同的执行空间，不能简单复用 Lab4 的内核线程栈。

最终版本的 `kernel_execve()` 使用临时 trapframe 调用 `do_execve()`；装载成功后先关闭 S 态中断，利用汇编切离活动 C 栈，将陷阱帧搬运至内核栈顶部，再进入恢复路径。由于源和目的区域可能重叠，采用从高地址向低地址搬运，避免覆盖尚未读取的现场。

#### 思考题：用户程序何时被预加载到内存？

构建时用户源文件先编译链接成 ELF，再作为二进制数据链接进内核。启动加载内核镜像时 ELF 字节已随内核进入内存；但此时它们只是内核中的数据，并未形成用户进程的可执行地址空间。直到 `user_main()` 调用 `kernel_execve()`，装载器才依据 ELF 段信息建立用户映射并设置入口。

通用操作系统通常从文件系统读取可执行文件，并可借助按需分页推迟实际页面装入。本实验尚未建立完整文件系统，采用嵌入 ELF 的方式简化了程序装载和课程测试。

### 功能模块三：用户进程复制

**负责人**  2411846－鞠昀慧

#### 模块功能描述

**涉及文件**  `kern/process/proc.c`、`kern/mm/vmm.c`、`kern/mm/pmm.c`。

**需要实现的函数**

```c
int do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf);
static int copy_mm(uint32_t clone_flags, struct proc_struct *proc);
static void copy_thread(struct proc_struct *proc, uintptr_t stack, struct trapframe *tf);
int dup_mmap(struct mm_struct *to, struct mm_struct *from);
int copy_range(pde_t *to, pde_t *from, uintptr_t start, uintptr_t end, bool share);
```

**功能说明与 SPEC**

`do_fork()` 创建 PCB、内核栈、地址空间与子进程运行现场。普通 fork 通过 `copy_mm()` 创建独立 mm，`dup_mmap()` 复制 VMA，`copy_range()` 复制有效物理页；`CLONE_VM` 路径共享 mm。`copy_thread()` 复制陷阱帧，设置子进程 a0 为 0、context.ra 为 forkret。父进程返回子 PID，用户子进程首次运行时通过 sret 恢复用户态；新建内核线程则通过 sret 返回 S 态。

#### 最终提示词

````text
[PROMPT]
实现 uCore RISC-V Lab5 的用户进程复制，填写 kern/process/proc.c、kern/mm/vmm.c、kern/mm/pmm.c 中 Lab5 function3 对应区域。复用 Lab4 的 PCB、内核栈、页映射、引用计数和上下文切换机制。先实现普通 fork 的完整地址空间复制，COW 作为独立 Challenge 后续扩展。保留教师接口、实验标记及评分脚本。

[RELY]
数据结构和宏：struct proc_struct、struct mm_struct、struct vma_struct、struct Page、struct trapframe、struct context、CLONE_VM、MAX_PROCESS、PROC_UNINIT、PROC_RUNNABLE、PTE_V、PTE_USER、PGSIZE、PTSIZE、KSTACKSIZE、E_NO_MEM、E_NO_FREE_PROC。
已有进程管理函数：alloc_proc()、setup_kstack()、put_kstack()、get_pid()、hash_proc()、set_links()、wakeup_proc()、trap_in_kernel()、local_intr_save/restore()、forkret。
已有虚拟内存函数：mm_create()、mm_destroy()、mm_count_inc()、setup_pgdir()、put_pgdir()、vma_create()、insert_vma_struct()、exit_mmap()、lock_mm()、unlock_mm()。
已有页操作：get_pte()、pte2page()、alloc_page()、free_page()、page2kva()、page_insert()、page_ref()、memcpy()、PADDR()。

[GUARANTEE]
- 实现 int do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf)。
- 实现 static int copy_mm(uint32_t clone_flags, struct proc_struct *proc)。
- 实现 static void copy_thread(struct proc_struct *proc, uintptr_t stack, struct trapframe *tf)。
- 实现 int dup_mmap(struct mm_struct *to, struct mm_struct *from)。
- 实现 int copy_range(pde_t *to, pde_t *from, uintptr_t start, uintptr_t end, bool share)。

[SPECIFICATION]
- do_fork()：检查 nr_process 是否达到 MAX_PROCESS，超限返回 -E_NO_FREE_PROC。依次申请 PCB、分配独立内核栈、复制地址空间并准备子进程现场，设置父进程为 current。所有资源初始化成功后才在本地中断保护下分配 PID、登记哈希表和进程链关系并唤醒。失败按逆序释放内核栈和 PCB，地址空间的局部失败由 copy_mm() 清理，不把未完成进程加入可运行集合。
- copy_mm()：当前进程没有 mm 时保留内核线程地址空间；CLONE_VM 为真时共享原 mm。普通 fork 创建 mm 和独立根页表，在原 mm 锁保护下调用 dup_mmap()。成功后增加 mm 引用并设置 proc->mm 和 proc->pgdir。页表创建失败释放 mm；复制失败撤销已建立的用户映射、释放页表和 VMA/mm。不要把 mm 引用计数与数据物理页引用计数混淆。
- copy_thread()：将父 trapframe 复制到子内核栈顶部，子 a0 置 0；用户进程恢复传入的用户 sp，当 trap_in_kernel(tf) 为真且 stack 为零时，将恢复后的 sp 设置为子内核栈顶（proc->kstack + KSTACKSIZE）；否则使用传入的 stack。设置 context.ra 为 forkret，context.sp 指向新 trapframe，保证首次调度进入异常返回路径，而父进程从 do_fork() 获得子 PID。
- dup_mmap()：遍历原 VMA 链表，按原区间和 vm_flags 创建新 VMA，使用 insert_vma_struct() 保持有序，调用 copy_range(..., 0) 复制有效页。遇到失败返回错误，由上层回滚已完成的地址空间复制。
- copy_range()：检查起止地址页对齐且属于合法用户范围。调用 get_pte(from, start, 0)，不为父进程创建页表；缺少页表时跳过对应未映射范围，只有有效 PTE 才处理。普通复制模式分配新物理页，复制 PGSIZE 字节并以原 PTE_USER 权限建立子映射；share 为真时复用原页。page_insert() 负责引用计数，映射失败时释放尚未映射的新页并返回错误，已建立映射交给上层清理。
- 验收：父子 fork 返回值分别为子 PID 和 0；普通 fork 的数据互不影响；exit、forktest 等课程用例通过，子进程退出后物理页、页表、内核栈和 PCB 得到回收，init 空闲页数检查通过。
````

#### 实现迭代过程

**遇到的问题。** forktest 中子进程均完成执行，但早期版本退出后的空闲页数检查失败。

**问题解决策略。** 区分用户页、页表页与 SLOB 分配的 PCB 等对象，核对引用计数和整页回收；修复 SLOB 后复测。

**最终结果。** forktest 通过，后续 COW 多级 fork 测试亦通过。

#### 实现说明

基础版本中 `copy_range()` 使用 `get_pte(from,start,0)` 查找叶项，跳过未映射范围，调用 `alloc_page()` 分配数据页，再执行 `memcpy(page2kva(target),page2kva(source),PGSIZE)`，最后调用 `page_insert()`。Challenge 将这一过程替换为共享映射，并将复制延迟到首次写入。两种版本分别保存，便于回归测试及对照分析。

### 功能模块四：进程退出、等待与控制

**负责人**  2411690－白诗雨

#### 模块功能描述

**涉及文件**  `kern/process/proc.c`、`kern/schedule/sched.c`。

**需要实现的函数**

```c
int do_exit(int error_code);
int do_wait(int pid, int *code_store);
int do_yield(void);
int do_kill(int pid);
```

**功能说明与 SPEC**

`do_exit()` 释放地址空间引用，在最后一个 mm 使用者退出时回收用户映射，将进程置为 `PROC_ZOMBIE` 并保存退出码，唤醒等待的父进程，将孤儿进程交给 initproc。`do_wait()` 检查目标进程及用户缓冲区，等待子进程成为僵尸后回收 PCB 和内核栈。`do_yield()` 设置 need_resched；`do_kill()` 设置 PF_EXITING 并唤醒可中断睡眠的目标。idleproc、initproc 不允许作为普通进程退出。

#### 最终提示词

````text
[PROMPT]
实现 uCore RISC-V Lab5 的进程退出、等待、让出和终止功能，填写 kern/process/proc.c 中 Lab5 function4 对应区域，并与 function2 的 do_wait() 衔接。沿用已有调度器、进程链表、哈希表和系统调用接口。明确地址空间释放与 PCB/内核栈最终回收的两个阶段，避免释放当前仍在使用的内核栈。

[RELY]
数据结构和宏：struct proc_struct、struct mm_struct、current、idleproc、initproc、parent、cptr、optr、yptr、PROC_ZOMBIE、PROC_SLEEPING、WT_CHILD、WT_INTERRUPTED、PF_EXITING、E_KILLED、E_BAD_PROC、E_INVAL、boot_pgdir_pa。
已有或复用的接口：activate_pgdir()、mm_count_dec()、exit_mmap()、put_pgdir()、mm_destroy()、find_proc()、wakeup_proc()、schedule()、unhash_proc()、remove_links()、put_kstack()、kfree()、proc_user_mem_check()、local_intr_save/restore()。

[GUARANTEE]
- 实现 static void release_current_mm(void) 和 int do_exit(int error_code)。
- 实现 int do_wait(int pid, int *code_store)、int do_yield(void)、int do_kill(int pid)。
- 保持系统调用返回值、进程状态、父子链关系及资源所有权一致；COW 版本另行适配内核写用户空间的操作。

[SPECIFICATION]
- release_current_mm()：若 current->mm 非空，先解除 current 对 mm 的关联并切换到 boot_pgdir_pa，避免 CPU 继续使用将被释放的根页表。减少 mm 引用，最后一个引用消失时调用 exit_mmap()、put_pgdir()、mm_destroy()；共享 mm 仍有引用时不得释放。
- do_exit()：禁止 idleproc 或 initproc 正常退出。释放地址空间后保存并关闭本地中断，将进程置为 PROC_ZOMBIE，记录 error_code；若父进程处于 WT_CHILD 等待则唤醒。逐个将子进程迁移到 initproc 的子链表，维护 parent/cptr/optr/yptr 双向关系，若收养的子进程已是僵尸则唤醒正在等待的 initproc。调用 schedule() 放弃 CPU，僵尸进程不应重新恢复执行；不能在此释放自己的 PCB 或内核栈。
- do_wait()：负 PID 返回 -E_BAD_PROC；非空 code_store 必须通过可写用户缓冲区检查，允许内核调用使用合法内核地址。循环检查 PF_EXITING 并处理终止请求。pid 非零时仅允许等待自己的指定子进程；pid 为零时扫描任意已退出子进程。无符合条件的子进程返回 -E_BAD_PROC；存在子进程但均未退出时将 current 置为 PROC_SLEEPING、wait_state 置 WT_CHILD 并调度，恢复后重新检查条件。找到僵尸后先写回退出码，再解除哈希和进程链关系，恢复中断状态后释放其内核栈与 PCB，返回 0。基础版本使用经过校验的直接写入；Challenge 改用 copy_to_user()，失败时保留僵尸供后续回收。
- do_yield()：只设置 current->need_resched=1 并返回 0，由合适的调度点完成实际切换，不在包装函数内释放任何资源。
- do_kill()：在本地中断保护下查找 PID；不存在、initproc、僵尸或已标记退出的目标返回 -E_INVAL。合法目标设置 PF_EXITING，若 wait_state 含 WT_INTERRUPTED 则唤醒，使其在后续安全执行点处理终止请求。恢复进入临界区前的中断状态，不直接销毁目标当前使用的栈或页表。
- 验收：exit 检查退出码与等待回收，yield 检查主动让出，spin 检查终止和调度，badarg 检查非法参数，forktest 检查大量子进程回收。全部用户进程退出后应通过 init 的空闲物理页与进程数量检查。
````

#### 实现迭代过程

**遇到的问题。** 退出时当前内核栈仍在使用，不能直接释放；等待路径还需检查用户退出码缓冲区。

**问题解决策略。** 采用僵尸状态与父进程等待回收的两阶段流程；检查目标 PID、父子关系和用户指针。

**最终结果。** exit、yield、spin、badarg 课程测试通过。

#### 实现说明

退出与回收分为两个阶段的原因是子进程在 `do_exit()` 中仍然使用自己的内核栈，不能立即销毁该栈。父进程在 `do_wait()` 中找到僵尸子进程，写回退出码后解除哈希表和进程链关系，释放内核栈和 PCB。时钟中断设置 `need_resched`，从用户态陷阱返回前可触发调度；这比 Lab4 仅依赖显式调度点的情况进一步完善。

### 基础实验实现迭代及兼容性修复

在原有 TODO 实现之外，实际编译和测试暴露出以下三处必要修复。没有通过修改测试内容或评分脚本获得分数。

| 问题 | 实际现象与定位 | 解决方法 |
| --- | --- | --- |
| GCC 指针类型检查 | kmalloc.c 中整数地址传入 kva2page 导致编译错误 | `free_pages(kva2page((void *)kva), 1 << order);`，明确转换为指针 |
| SLOB 空闲页回收 | forktest 子进程执行完成后，init 的 `nr_free_pages() == free_before` 检查失败 | slob_free 限制合并在同一页内；整页完全空闲时归还 PMM |
| divzero 编译优化 | 用户程序在 -O2 下未产生预期的除法执行路径，退出结果不符合课程测试 | Makefile 的 UCFLAGS 增加 -O0，仅针对用户程序；保留原测试与内核优化设置 |

C 语言整数除零属于未定义行为，RISC-V 的整数 DIV 指令本身也不会因除零产生硬件算术陷阱。因此 divzero 用例应按照课程程序实际行为解释，不能将其简单描述成硬件除零异常。评分由 116/130、123/130 最终提升至 130/130。

### 分支任务：双重 GDB 调试 QEMU

**负责人**  2411690－白诗雨

#### 实验目标及环境

客户机 GDB 调试 uCore 的 RISC-V 指令与 CSR；宿主机 GDB 调试 QEMU 的 C 源码。两者同时使用能够将 guest 指令的架构语义与模拟器内部实现对应起来。

选择 exit 用户程序，观察其第一次字符输出系统调用。实际地址受编译版本与选项影响，不要求与演示视频逐地址一致。

#### 调试操作与关键断点

```bash
make clean
make build-exit
# 终端一
make debug QEMU=/home/sui/qemu-4.1.1/riscv64-softmmu/qemu-system-riscv64
# 终端二
make gdb
# 终端三：先确认实际 QEMU PID，本次为 4764
sudo gdb -p 4764
```

客户机 GDB 使用 `add-symbol-file obj/__user_exit.out`、`hbreak user/libs/syscall.c:syscall`、`display /7i $pc` 和 `si` 定位 ecall。宿主机在 `trans_privileged.inc.c:24`（trans_ecall）与 `riscv_cpu_do_interrupt` 设置断点，后续在 trans_sret、helper_sret 和 op_helper.c:101 设置断点。

#### ecall 翻译及异常进入

| 观测位置 | 实际结果 |
| --- | --- |
| ecall 地址 | 0x8001e0 |
| a0 | 30（sys_putc） |
| a1 | 0x49（字符 I） |
| 用户 sp | 0x7ffffdc0 |
| trans_ecall | generate_exception(ctx, RISCV_EXCP_U_ECALL) |
| riscv_cpu_do_interrupt | exception_index = 8 |
| __alltraps 入口附近 | 0xffffffffc0200c60 |
| sepc / scause | 0x8001e0 / 8 |
| sstatus | 0x40020（SPP=0，SIE=0，SPIE=1） |

QEMU 翻译器识别 ecall 后生成异常相关 TCG 操作并结束当前翻译块，不继续进行正常指令链式连接。执行生成的代码时进入异常处理，模拟 CPU 记录异常原因、保存返回地址并转入 S 态陷阱入口。客户机随后保存现场并调用 syscall。输出字符 I 与参数 0x49 一致。

![QEMU 命中 trans_ecall](./images/gdb_trans_ecall.png)

> 图 1　客户机定位 ecall，宿主机命中 trans_ecall 的异常生成位置。

![QEMU 处理用户态环境调用异常](./images/gdb_ecall_interrupt.png)

> 图 2　宿主机命中 riscv_cpu_do_interrupt，异常编号为 8。

![用户态进入内核态](./images/gdb_enter_kernel.png)

> 图 3　客户机进入 __alltraps，观察 PC、sepc、scause 和 sstatus。

#### sret 翻译及异常返回

客户机执行 `disassemble __trapret`，定位 `0xffffffffc0200d30` 的 sret，对该地址设置硬件断点，并以 `sepc == 0x8001e4` 作为筛选条件。此时用户栈已恢复，sscratch 为内核栈顶 `0xffffffffc0495000`。宿主机先命中 trans_sret（trans_privileged.inc.c:43），再命中 helper_sret（op_helper.c:75），最后在该函数第 101 行 `return retpc` 读取更新后的状态。

![QEMU 命中 trans_sret](./images/gdb_trans_sret.png)

> 图 4　客户机单步执行 sret，宿主机捕获对应指令翻译。

![helper_sret 执行前](./images/gdb_helper_before.png)

> 图 5　QEMU helper_sret 执行前读取 priv、sepc 和 mstatus。

| 观察量 | helper_sret 执行前 | 即将返回时 |
| --- | --- | --- |
| env->priv | 1（S 态） | 0（U 态） |
| env->mstatus | 0x40020 | 0x40002 |
| SPP | 0 | 0 |
| SIE | 0 | 1 |
| SPIE | 1 | 0（本 QEMU 版本实现） |
| 返回目标 | sepc=0x8001e4 | retpc=0x8001e4 |

![helper_sret 执行后](./images/gdb_helper_after.png)

> 图 6　宿主机实际观测到特权级 1→0。

源码通过 `get_field(mstatus,MSTATUS_SPP)` 取得返回特权级，通过 `riscv_cpu_set_mode(env,prev_priv)` 切换模式，并更新 mstatus，返回 retpc。需要注意，SPIE 清零是本次 QEMU 4.1.1 实际源码和寄存器观测结果，不应将这一行为推广为所有版本的 RISC-V 规范语义。

删除宿主断点并继续执行后，客户机 GDB 显示 PC=0x8001e4、SP=0x7ffffdc0、a0=0；该地址恰为 ecall 后的下一条指令。两侧数据相互印证，完成 U→S→U 的闭环验证。

![返回用户态最终检查](./images/gdb_return_user.png)

> 图 7　客户机实际返回用户态，PC 与宿主 retpc 一致。

#### TCG 原理及与 Lab2 的联系

TCG（Tiny Code Generator）是 QEMU 的动态翻译机制。翻译阶段将 guest 指令转换为中间操作，再生成宿主机可执行代码并组织为翻译块（TB）；运行阶段执行这些代码，必要时调用 helper 处理特权级、异常等复杂语义。trans_sret 属于翻译阶段，helper_sret 属于运行阶段，不能把二者混为一谈。缓存的 TB 可能被重复利用，因此不是每次执行 guest 指令都重新命中翻译函数。

Lab2 的 Sv39 地址翻译关注 guest 虚拟地址到 guest 物理地址的转换，涉及 satp、VPN、PTE、访问权限和 TLB；TCG 则关注 guest 指令到 host 指令的转换。二者在 QEMU 执行访存指令时相互配合，但属于不同层次。COW 的权限异常正是由 guest 页表权限检查触发，随后进入模拟 CPU 的异常处理流程。

#### AI 辅助调试迭代

| 实际问题 | 排查与处理 |
| --- | --- |
| 内核高地址断点未命中 | 改用硬件断点，在合适的启动阶段继续 |
| 用户 ELF 符号已加载但地址尚未映射 | 使用硬件断点等待用户程序实际装载 |
| trans_ecall 函数名断点未成功 | 根据实际源码位置设置行断点 |
| 宿主 GDB 正在继续运行时无法立即输入命令 | 中断宿主执行后设置断点，再协调两侧 continue 与 si |
| sret 断点可能命中其他返回路径 | 依据实际 sepc 添加条件，筛选目标系统调用 |

#### 最终提示词

````text
[PROMPT]
按照实验指导书完成 Lab5 双重 GDB 分支任务，以本机 QEMU 4.1.1 与 exit 用户程序实际反汇编为准。分别使用客户机 RISC-V GDB 和宿主机 GDB，跟踪一次用户态 ecall 到 sret 的完整流程。依据实际反汇编地址和调试输出，不修改内核核心算法。每一步明确操作的终端及下一处观测点。

[RELY]
客户机命令：make build-exit、make debug、make gdb、add-symbol-file、hbreak、display /7i $pc、si、continue、info registers、disassemble。
宿主机命令：gdb -p、break、list、print、continue、info breakpoints、delete；依据实际 QEMU 进程 PID 附加。
源码位置：user/libs/syscall.c、kern/trap/trapentry.S、QEMU target/riscv/insn_trans/trans_privileged.inc.c、cpu_helper.c、op_helper.c。
关键变量：pc、sp、a0～a5、sepc、scause、sstatus、sscratch、env->priv、env->sepc、env->mstatus、cs->exception_index、retpc。

[GUARANTEE]
- 建立三个终端的协同调试流程，记录客户机指令、宿主机源码断点与实际寄存器值。
- 分别观察 trans_ecall、riscv_cpu_do_interrupt、trans_sret、helper_sret，区分 TCG 翻译阶段与实际执行阶段。
- 给出 U→S→U 的证据链、TCG 与 Lab2 地址翻译的关系及真实排错记录。

[SPECIFICATION]
- 启动：构建 exit 用户程序，启动 QEMU 调试模式，客户机 GDB 加载内核与用户符号；宿主机 GDB 附加实际 QEMU 进程。用户页尚未映射时使用硬件断点等待装载，不依赖提前读取用户虚拟地址。
- ecall：先定位用户库实际 ecall 地址，记录 a0 调用号、a1 参数和 sp。宿主机对 trans_ecall 设置源码断点，客户机单步触发，观察 generate_exception() 与翻译块结束逻辑；再进入 riscv_cpu_do_interrupt 检查异常编号。客户机停在陷阱入口附近时读取 sepc、scause、sstatus，解释 SPP、SIE、SPIE 的变化及内核栈切换。
- sret：反汇编 __trapret 并定位实际 sret 指令，必要时按 sepc 设置条件断点，筛选目标系统调用。观察 RESTORE_ALL 恢复后的 sp、sscratch 和 sepc；宿主机分别观察 trans_sret 和 helper_sret，说明生成 helper 调用与执行 helper 的区别。若翻译块已缓存，不能把未命中翻译断点误认为指令没有执行。
- 特权级验证：记录 helper_sret 执行前的 priv、sepc、mstatus，并在返回位置观察 priv 变为 0、mstatus 更新与 retpc。清除宿主调试断点后继续执行，在客户机读取 pc、sp、a0，核对返回地址为原 ecall 地址加 4，用户栈与返回值符合实际调用。
- 理论与验收：说明 TCG 将 guest 指令转换为宿主机可执行代码并缓存翻译块，Sv39 则负责 guest 虚拟地址到 guest 物理地址的翻译。保留真实截图和断点排错记录，解释实际地址与视频不同的原因。
````

### Challenge 1：Copy on Write（写时复制）

**负责人**  2411690－白诗雨

#### 模块功能描述

**功能说明与 SPEC**

普通 fork 即使子进程只读或随后 exec，也要复制已映射的用户页。COW 保留独立页表，将原本可写的私有页改为共享只读映射；只有写入发生时才进行复制。原本只读的页仍保持只读，不得错误提升权限。

| 涉及文件 | 修改内容 |
| --- | --- |
| `libs/riscv.h`、`kern/mm/mmu.h` | 使用 RSW 的 bit 8，定义 `PTE_COW=0x100` |
| `kern/mm/pmm.c` | `copy_range()` 共享物理页、更新父子权限、刷新 TLB |
| `kern/mm/vmm.h`、`kern/mm/vmm.c` | 声明并实现 `do_pgfault()`、`cow_resolve()`，适配 `copy_to_user()` |
| `kern/trap/trap.c` | 接入用户态 Store Page Fault |
| `kern/process/proc.c` | 修改 `proc_user_mem_check()` 及 `do_wait()` 写回退出码的路径 |
| `user/cowtest.c`、`user/cowprotect.c` | 五项功能测试和一项权限保护测试 |

**需要实现或修改的函数**

```c
int copy_range(pde_t *to, pde_t *from, uintptr_t start, uintptr_t end, bool share);
static int cow_resolve(struct mm_struct *mm, uintptr_t addr);
int do_pgfault(struct mm_struct *mm, uint32_t error_code, uintptr_t addr);
bool copy_to_user(struct mm_struct *mm, void *dst, const void *src, size_t len);
static bool proc_user_mem_check(const void *ptr, size_t len, bool write);
void exception_handler(struct trapframe *tf);
int do_wait(int pid, int *code_store);
```

#### 最终提示词

````text
[PROMPT]
以已经通过 130/130 的 Lab5 为基础，在独立 lab5_cow 目录完成 Challenge。沿用现有页表与引用计数接口，保留实验标记和课程评分脚本，不改变原测试。先实现共享，再实现用户写入缺页和内核写入适配，最后通过专项测试与实际页表日志验证，不仅依赖课程评分。

[RELY]
数据结构和宏：struct Page、struct mm_struct、struct vma_struct、struct trapframe、PTE_SOFT、PTE_USER、PTE_V/R/W/X/U/A/D、VM_WRITE、PGSIZE、PGOFF、CAUSE_STORE_PAGE_FAULT、E_INVAL、E_NO_MEM、E_KILLED。
已有函数：get_pte()、pte2page()、pte_create()、page_insert()、page_remove_pte()、page_ref()、page2pa()、page2kva()、alloc_page()、free_page()、tlb_invalidate()、user_mem_check()、trap_in_kernel()、local_intr_save/restore()、memcpy()。
衔接接口：dup_mmap()、do_fork()、exception_handler()、proc_user_mem_check()、do_wait()、copy_to_user()；使用 trapframe.tval 获取异常地址。

[GUARANTEE]
- 在 libs/riscv.h 与 kern/mm/mmu.h 定义 PTE_COW=0x100，保持 PTE_USER 原定义。
- 修改 int copy_range(pde_t *to, pde_t *from, uintptr_t start, uintptr_t end, bool share)。
- 实现 static int cow_resolve(struct mm_struct *mm, uintptr_t addr) 和 int do_pgfault(struct mm_struct *mm, uint32_t error_code, uintptr_t addr)，在 vmm.h 声明公开接口。
- 修改 void exception_handler(struct trapframe *tf)、bool copy_to_user(struct mm_struct *mm, void *dst, const void *src, size_t len)、static bool proc_user_mem_check(const void *ptr, size_t len, bool write) 及 int do_wait(int pid, int *code_store) 的退出码写回路径。
- 新增 user/cowtest.c、user/cowprotect.c；保留原基础测试与普通 fork 的用户可见语义。

[SPECIFICATION]
- 标志位：使用 Sv39 RSW 的 bit 8，区分原本可写但暂时清除 W 的 COW 页与真正只读页。pte_create() 必须保留软件权限位；物理页号提取不得将 COW 位当成地址。
- copy_range()：遍历有效父页表项，保留 PTE_USER|PTE_COW 权限。普通 fork 的原可写页将 W 清零、COW 置一；已经是 COW 的页继续继承标记；原只读页不新增 COW。先用 page_insert() 将同一物理页映射给子进程，成功后修改父进程原可写映射并刷新父页对应 TLB。page_insert() 自动增加引用，禁止重复加引用。建立映射失败时返回错误，由上层清理子地址空间；父进程已转换的合法 COW 页仍可通过后续缺页恢复。
- cow_resolve()：拒绝空 mm 或页表；检查异常地址所在 VMA 允许写入，按页对齐地址查找有效 PTE，要求 V/U/R/COW 均置位且 W 清零。检查物理页引用数为正。保存本地中断状态并保护页表更新及引用计数修改；本实验针对单核，不能把关中断当成多核互斥。
- 引用数为 1 时使用 page_insert() 更新同一物理页权限，置 W、清 COW，保持引用计数不变。引用数大于 1 时分配新页，复制完整 PGSIZE 字节，调用 page_insert() 替换当前映射，由既有接口减少旧页引用并增加新页引用。分配失败返回 -E_NO_MEM，映射失败释放尚未建立映射的新页；不得在失败时写入共享页或放宽原权限。所有返回路径恢复保存的中断状态。
- do_pgfault() 与 exception_handler()：只将来自用户态的 CAUSE_STORE_PAGE_FAULT 交给 COW 处理；其他异常沿用原策略。处理成功不增加 epc，以便 sret 后重新执行失败的 store 指令；处理失败保持非法访问处置。真正只读页不能通过 COW 获得写权限。
- proc_user_mem_check()：检查地址范围、长度溢出、VMA 权限及逐页有效用户映射。读操作要求 R；写操作允许普通 W 页或具有 R/COW 标记的暂时只读页。该函数只做检查，不代替真正的写时复制。
- copy_to_user()：零长度直接成功；检查长度溢出及整个目标范围的 VMA 权限。mm 为空时按内核地址路径复制；用户地址路径先逐页检查 V/U，对 COW 页调用 cow_resolve()，随后重新查找 PTE 并确认 V/U/W。全部目标页准备成功后才通过 page2kva() 和页内偏移分段复制，正确处理跨页范围。禁止绕过 COW 直接通过内核映射修改共享数据。失败返回 false，恢复中断状态。
- do_wait()：使用 copy_to_user() 写回退出码，失败返回 -E_INVAL，不提前回收僵尸进程。其他进程控制代码保持不变。
- 观测日志：共享成功后打印父子实际 PA、引用计数与低十位 flags；复制成功后打印新旧 PA、旧引用数变化与新引用数；同页恢复成功后打印原 PA 与 flags；内核主动解除 COW 后记录 KWRITE。日志只用于观测，不改变核心分支或引用计数。
- 验收：cowtest 验证子写父不变、父写子不变、单引用恢复、多级 fork、waitpid 写回；cowprotect 验证真正只读页写入产生 Store Page Fault，非法进程以 -E_KILLED 退出且父进程数据不变。检查两组测试的内存回收结果，提取 SHARE/COPY/REUSE/KWRITE 实测记录，最后重新 make grade 并确认 130/130。以状态机描述共享、复制、复用和释放；结合 Dirty COW 讨论权限与并发一致性，明确单核测试的实际验证范围。
````

#### 实现说明

**（1）共享映射与权限降级**

`pte_create()` 直接将 PPN、V 与传入的权限合并，因此能保留 bit 8。`PTE_USER` 不包含 COW，复制权限时必须显式加入该位。

```c
uint32_t perm = *pte & (PTE_USER | PTE_COW);
if (!share && (perm & PTE_W)) {
    perm = (perm & ~PTE_W) | PTE_COW;
}
int ret = page_insert(to, source, start, perm);
if (ret != 0) return ret;
if (!share && (*pte & PTE_W)) {
    *pte = (*pte & ~PTE_W) | PTE_COW;
    tlb_invalidate(from, start);
}
```

父子页表分别存在，但叶项指向同一物理页。`page_insert` 已维护引用计数，不能额外再增加一次。父进程也必须失去写权限，否则可直接修改共享内容；失效旧 TLB 翻译保证写权限降级能够被后续访问观察到。

**（2）缺页处理与单引用优化**

用户执行写指令时，如果叶 PTE 无 W，产生 cause=15 的 Store Page Fault。`exception_handler()` 将 `tf->tval` 交给 `do_pgfault()`；后者仅接受该异常类型。`cow_resolve()` 先检查 VMA 写权限、有效用户可读叶项及 COW 标记，并拒绝已有 W 的异常映射。随后在本地中断保护下读取引用计数。

- ref=1：`page_insert(mm->pgdir, old_page, la, perm)` 更新同页权限，引用计数不变。
- ref>1：分配新物理页，复制 PGSIZE 字节，再用 `page_insert` 替换当前映射；旧页引用减一，新页引用为一。

两种成功路径均置 W、清 COW，并刷新地址对应的 TLB。与 ecall 不同，缺页处理不增加 epc，返回后重新执行原写指令。

**（3）内核写用户空间**

`proc_user_mem_check` 对写入允许合法 W 页或带 R/COW 的用户页，但不直接赋予写权限。`copy_to_user` 对长度溢出、VMA、叶 PTE 进行检查，逐页处理 COW 并复查 W。随后通过 `page2kva(page)+PGOFF(addr)` 写入实际物理页的内核映射，跨页时分段复制。`do_wait()` 在回收子进程之前调用这一接口；失败时返回错误而不继续回收该子进程。

通过内核映射写入本身会绕过用户 PTE 的硬件写权限，因此前面的权限校验和 COW 解除绝不能省略。实验使用单核本地中断保护，并不等价于多核页表锁。

#### 普通 fork 与 COW fork 的对比

| 对比项目 | 普通 fork（基础版本） | COW fork（扩展版本） |
| --- | --- | --- |
| 进程地址空间 | 独立 VMA 与页表 | 独立 VMA 与页表 |
| 已映射用户数据页 | 创建时分配并复制 | 创建时共享原物理页 |
| 原可写页的权限 | 保持可写 | 父子映射均清除 W、设置 COW |
| 原只读页 | 复制并保持只读 | 共享并保持只读，不设置 COW |
| 数据页引用计数 | 父子数据页各自维护 | 建立共享映射时增加引用 |
| 首次写入原可写页 | 直接执行 | 触发 Store Page Fault |
| 多引用 COW 页写入 | 不涉及 COW | 分配新页并复制，隔离写入 |
| 单引用 COW 页写入 | 不涉及 COW | 恢复 W、清除 COW，无须复制 |
| fork 后立即 exec | 已复制的数据页可能很快被释放 | 未写入的共享页无须提前复制 |
| 主要实现代价 | fork 阶段集中分配、复制 | 额外的权限维护、缺页处理及 TLB 失效 |

两种方案保持相同的用户可见 fork 语义。COW 将数据页复制成本从进程创建阶段延迟到真正需要隔离写入的时刻；页表、VMA、PCB 和内核栈等结构仍需建立，不能将 COW 理解为完全不分配内存。

#### 有限状态机设计

状态以当前映射及关联物理页的引用计数描述。

| 状态 | W | COW | ref | 含义 |
| --- | --- | --- | --- | --- |
| S0 | 1 | 0 | 1 | 独占可写 |
| S1 | 0 | 1 | ≥2 | COW 共享 |
| S2 | 0 | 1 | 1 | 单引用 COW |
| S3 | 0 | 0 | ≥1 | 原本只读 |
| S4 | — | — | 0 | 物理页释放 |

```mermaid
flowchart TD
    S0["S0 独占可写 W=1 COW=0 ref=1"]
    S1["S1 共享 COW W=0 COW=1 ref≥2"]
    S2["S2 单引用 COW W=0 COW=1 ref=1"]
    S3["S3 原本只读 W=0 COW=0"]
    S4["S4 释放 ref=0"]
    S0 -->|fork| S1
    S0 -->|正常写入| S0
    S1 -->|再次 fork 或剩余引用仍大于1| S1
    S1 -->|写入者复制成功| S0
    S1 -->|剩余引用降至1| S2
    S2 -->|写入恢复权限| S0
    S2 -->|再次 fork| S1
    S3 -->|fork 或拒绝非法写入| S3
    S0 -->|最后映射撤销| S4
    S2 -->|最后映射撤销| S4
    S3 -->|最后映射撤销| S4
```

复制成功时写入者进入 S0，旧物理页的其余映射仍处于 S1 或进入 S2。S3 的非法写入不会产生可写映射，故图中为拒绝操作；进程终止后再由解除映射路径决定物理页是否释放。分配失败不发生成功转换。引用计数以区间分类，因此状态集合有限。

#### 实现迭代过程与 AI 排错记录

| 迭代 | 实际问题 | 定位及解决 | 结果 |
| --- | --- | --- | --- |
| 初次 COW 实现 | 基础评分已满分，但专项测试尚未验证 | 新增 cowtest 五项断言 | 前四项通过 |
| 内核写入失败 | Test 5 在写入退出码 123 时 panic；cause=0xf、SPP=1、tval=0x802004 | 用 grep 核对 do_wait 和 copy_to_user；addr2line 将 EPC 定位到 libs/string.c:335，返回地址定位到 vmm.c:337 | 确认 copy_to_user 仍为旧版直接 memcpy |
| 修复写入路径 | 内核直接写入只读 COW 映射 | 完整替换 copy_to_user，逐页解除共享后从内核映射写入 | 五项全部通过，内存检查通过 |
| 增加观测 | SHARE 有 1536 条，其他三类日志为 0 | grep 检查源码、strings bin/kernel 检查编译产物，确认 vmm.c 未包含日志；用带备份及匹配检查的脚本补齐 | 四类日志全部出现 |
| 权限保护 | 需要区分真正只读页和 COW 页 | 增加 cowprotect，子进程尝试写只读数据 | 子进程退出码 -9，父进程数据保持不变 |
| 最终回归 | 新增机制及日志可能影响原功能 | make grade | 130/130 |

本次协作中，基础评分并未覆盖所有内核写入 COW 页的情况。专项用例发现遗漏，反汇编地址定位和源码检查确定故障路径，修复后再通过同一用例验证，形成可复现的排错闭环。日志缺失也通过源码和二进制字符串进行分层定位，而不是直接改动已正确工作的算法。

#### Dirty COW 原理及安全性分析

Dirty COW（CVE-2016-5195）是 Linux 私有内存映射写时复制路径中的竞争条件漏洞。核心问题是并发条件下权限判断与后续实际访问所依据的页面状态可能不一致，使本不应获得写入权限的访问突破保护。它提示我们必须维护权限检查、物理页引用与实际写入之间的一致性。

本实验采用独立 COW 位区分临时只读与真正只读；`cow_resolve` 同时校验 VMA 和 PTE；`copy_to_user` 先解除共享再写入；引用计数保护页面生命周期，本地中断保护单核关键路径，TLB 失效同步权限变化。`cowprotect` 对只读页面进行负向测试，证实该场景中的非法写入被拒绝。

**错误机制与修复措施对照**

| 潜在错误设计 | 可能后果 | 本实验的处理措施 |
| --- | --- | --- |
| 父进程仍保留 W | 直接改写共享页，破坏数据隔离 | 父子映射同步降级写权限，失效旧 TLB |
| 所有只读页均被当成 COW | 真正只读页被错误提升写权限 | 使用独立 PTE_COW 位，区分两种页面 |
| 缺页恢复不检查 VMA | 违反逻辑地址空间权限 | 同时校验 VMA 和 PTE |
| 引用计数不正确 | 泄漏或提前释放共享页 | 复用 page_insert 等页管理接口 |
| 内核直接写 COW 用户页 | 内核缺页异常，或通过物理页映射破坏隔离 | copy_to_user 先解除 COW，再检查权限并写入 |
| PTE 更新后未失效 TLB | 继续使用过期的映射或权限 | 使用 tlb_invalidate 维护一致性 |
| 并发修改导致检查与使用不一致 | 页面状态或权限发生竞争 | 单核关键路径采用本地中断保护；多核需额外同步 |

其中，内核写入错误已通过真实的 Test 5 失败和修复后复测形成对照：原路径直接 memcpy 至用户地址，产生 S 态 Store Page Fault 并触发 panic；改用逐页解除 COW 的 copy_to_user 后，退出码 123 正确写回且内存回收检查通过。Test 6 则验证了原只读页面的保护边界。以上是本实验的实际错误案例与负向测试，其余各项为设计风险分析，并非分别运行过的故障注入实验。

本实验验证的是单核 uCore 的 COW 权限及资源一致性。Linux Dirty COW 的文件映射和并发竞争机制不属于此次复现实验；扩展至多核时还需要页表锁、引用计数同步、权限重检和跨 hart TLB shootdown。

参考：CVE 官方记录 https://www.cve.org/CVERecord?id=CVE-2016-5195 （供核对）。

## 五、测试与验证

### 5.1 普通编译与启动

在最终 COW 版本的源码根目录中执行 `make clean`、`make build-cowtest` 和 `make qemu`，启动内核并运行专项用户程序。关键输出如下。

```text
check_alloc_page() succeeded!
check_pgdir() succeeded!
check_boot_pgdir() succeeded!
kmalloc_init() succeeded!
check_vma_struct() succeeded!
check_vmm() succeeded.
kernel_execve: pid = 2, name = "cowtest".
```

启动自检通过，PID 2 成功装载并执行用户程序。完整专项运行结果见下文。

### 5.2 课程评分

```bash
make grade 2>&1 | tee cow_final_grade.log
```

| 测试 | result | output | 验证内容 |
| --- | --- | --- | --- |
| badsegment | OK | OK | 非法地址访问 |
| divzero | OK | OK | 课程除零用例预期行为 |
| softint | OK | OK | 非法软件中断相关行为 |
| faultread | OK | OK | 非法读取 |
| faultreadkernel | OK | OK | 用户态内核地址保护 |
| hello | OK | OK | 用户程序启动与输出 |
| testbss | OK | OK | BSS 初始化 |
| pgdir | OK | OK | 用户页表展示 |
| yield | OK | OK | 主动让出 CPU |
| badarg | OK | OK | 系统调用参数检查 |
| exit | OK | OK | 退出及等待 |
| spin | OK | OK | 调度与终止 |
| forktest | OK | OK | 进程复制与回收 |

最终终端记录：`Total Score: 130/130`。添加安全性测试文件后再次评分仍为 130/130。最后一次 forktest 用时 3.2s（含调试日志输出）。COW 的复制量分析见 5.4。

![最终课程评分](./images/lab5_grade.png)

> 图 8　查看最终评分日志，13 项测试均通过，总分 130/130。

### 5.3 COW 功能专项测试

```bash
make clean
make build-cowtest
make qemu 2>&1 | tee cow_test.log
```

初次使用 `make run-cowtest` 时，Makefile 试图调用 Spike，返回 Error 127。改用 `build-cowtest` 与 `make qemu`，未修改评分脚本。最终实测结果：

![五项 COW 专项测试通过](./images/cow_test_pass.png)

> 图 9　五项功能测试全部通过，用户进程退出与内存回收检查通过。

| 用例 | 实际断言 | 结果 |
| --- | --- | --- |
| Test 1 | 子进程 100→200，父进程仍为 100 | PASS |
| Test 2 | 父进程 300→400，子进程仍为 300 | PASS |
| Test 3 | 子进程退出后父进程 500→600 | PASS |
| Test 4 | 孙进程写 800，子进程独立写 900，父进程仍为 700 | PASS |
| Test 5 | waitpid 写入退出码 123 | PASS |

### 5.4 共享、复制与复用的实际物理页证据

```text
[COW SHARE] va=0x802000 parent_pa=0x804a4000 child_pa=0x804a4000 ref=2 parent_flags=0x1d3 child_flags=0x113
[COW COPY] va=0x802000 old_pa=0x804a4000 new_pa=0x805ae000 old_ref=2->1 new_ref=1 flags=0x57
Test 1: child write isolation PASS
```

父子映射的 PA 相同，flags=0x1d3 与 0x113 均满足 W=0、COW=1；区别为 A/D 位。写入后新 PA 不同，旧引用 2→1，新引用为 1，flags=0x57 中 W 已置位且 COW 已清除。这直接支持延迟复制机制。

```text
[COW SHARE] va=0x802000 parent_pa=0x805ae000 child_pa=0x805ae000 ref=2 parent_flags=0x1d3 child_flags=0x113
[COW REUSE] va=0x802000 pa=0x805ae000 ref=1 flags=0xd7
Test 3: single reference write PASS
```

同一物理地址在 ref=1 时恢复 W，未分配新数据页。多级 fork 则观察到原物理页 0x805ae000 的引用计数 2→3→2→1，孙进程新页为 0x805b6000，子进程新页为 0x805ad000。

```text
[COW REUSE] va=0x802000 pa=0x805ae000 ref=1 flags=0xd7
[COW KWRITE] va=0x802004 COW resolved before kernel write
Test 5: kernel write to user memory PASS
init check memory pass.
```

Test 5 验证了内核通过 `copy_to_user()` 主动解除单引用 COW 页的过程。日志显示页面成功恢复写权限，随后退出码 123 正确写回用户空间，体现进程等待机制与 COW 内存管理机制的协同。

| 统计项（cowtest） | 实测次数 |
| --- | ---: |
| SHARE | 1536 |
| COPY | 10 |
| REUSE | 10 |
| KWRITE | 1 |

**定量分析。** COPY 与 REUSE 合计记录 20 次成功解除 COW 的页面处理事件，其中实际分配新数据页并复制 10 次，单引用页面直接恢复写权限 10 次，各占 50%。按 4 KiB 页大小计算，实际复制量为 10 × 4 KiB = 40 KiB。相对于每次解除 COW 都分配并复制新页的策略，单引用优化减少 10 次新数据页分配及额外 40 KiB 的数据复制操作。

这说明 COW 不仅将复制延迟到实际写入时，还能依据引用计数进一步判断复制的必要性。SHARE 的 1536 次是累计共享映射事件，并非独立物理页数量或峰值驻留页数；KWRITE 是内核主动处理 COW 的附加记录，与 COPY/REUSE 可能重合，不应相加作为独立缺页数。因此 50% 仅表示本次两类成功处理事件中复用的占比，不代表整个系统的内存节省率或性能加速比。

![COW 关键日志及操作次数统计](./images/cow_evidence.png)

> 图 10　从 cow_test_success.log 提取数据页共享、复制、复用和内核写入记录，并统计完整日志中的四类操作次数。

### 5.5 原本只读页面保护测试

```bash
make clean
make build-cowprotect
make qemu 2>&1 | tee cow_protect.log
```

![只读页面保护测试通过](./images/cow_protect_pass.png)

> 图 11　预期的用户态写入缺页异常，子进程被终止，父进程及内存回收检查正常。

| 观测量 | 实际值 |
| --- | --- |
| status | 0x40020，SPP=0 |
| epc | 0x800798 |
| tval | 0x800bf8 |
| cause | 0xf |
| 子进程退出码 | -9（-E_KILLED） |
| Test 6 | read-only page protection PASS |
| 内存检查 | init check memory pass. |

程序通过 `waitpid` 检查非法写入子进程的退出码，并断言父进程只读数据保持原值。这里的 trapframe 是预期的保护性异常，不是 kernel panic。

### Challenge 2：说明该用户程序是何时被预先加载到内存中的？与我们常用操作系统的加载有何区别，原因是什么？

**负责人**  2411564－刘欣怡

以 cowtest 为例，该用户程序通过三步预先加载到内存中。

1. **在编译链接阶段**：用户程序被编译成 ELF 文件，并通过 Makefile/链接脚本以二进制对象形式嵌入内核镜像，例如形成 `_binary_obj_user_cowtest_start` 这类符号。
2. **在 QEMU 启动阶段**：bootloader 把整个内核镜像读入物理内存，因此用户程序的 ELF 副本也随内核一起进入了物理内存，但它还只是内核地址空间中的一份 ELF 数据。
3. **在 execve 阶段**：内核执行 `kernel_execve` / `do_execve`，最终调用 `load_icode`。`load_icode` 解析 ELF program header，为 `PT_LOAD` 段分配物理页、建立用户页表映射，并把 ELF 段内容复制到新分配的用户物理页中。之后返回用户态执行。

与我们常用操作系统的区别

| 项目 | ucore | 常用 OS（如 Linux） |
|---|---|---|
| 可执行文件位置 | 编译时嵌入内核镜像 | 文件系统中 |
| 加载时机 | execve 时 load_icode 解析并复制 ELF 段 | execve 读 ELF，建立 VMA，文件页通常按需缺页读入 |
| 加载方式 | eager copy，一次性分配并复制段 | demand paging，代码/数据页首次访问时从文件/page cache 读入 |
| 文件映射 | 基本没有文件页 COW | 私有文件映射使用 COW，Dirty COW 就与这类路径相关 |

原因：ucore 实验没有完整文件系统和按需分页，所以用户程序作为内核镜像的一部分预置，load_icode 直接从内存中的 ELF 副本复制到用户地址空间。常用 OS 则从文件系统读 ELF，并常用 mmap 和缺页实现按需加载。

## 六、实验总结与收获

### 对操作系统的理解

Lab5 将前序实验的页分配、异常处理与线程调度连接到真实用户程序执行。用户态与内核态隔离通过 PTE 权限和特权级共同实现，系统调用提供受控入口；fork、exec、exit、wait 共同构成进程生命周期。COW 进一步体现逻辑地址空间与物理页面所有权可以分离，页面复制并不一定需要发生在 fork 时。

**本实验的重要知识点及其与 OS 原理的联系**

| 实验实现 | 对应原理与关系 |
| --- | --- |
| ELF、load_icode、VMA | 程序装载与虚拟地址空间布局 |
| satp、PTE、TLB | 分页地址翻译及内存保护 |
| ecall、trapframe、sret | 系统调用、异常和特权级转换 |
| fork、copy_thread | 进程创建、双返回语义和上下文恢复 |
| exit、wait、PROC_ZOMBIE | 进程生命周期与两阶段资源回收 |
| need_resched、yield、kill | 调度请求和进程控制 |
| PTE_COW、page_ref | 延迟复制、共享与引用计数 |
| copy_to_user | 用户指针校验和内核访问边界 |
| TCG、helper | 指令模拟与架构语义实现 |

**OS 原理中重要但本实验尚未完整涉及的内容**

- 完整文件系统及从文件动态装载程序、按需分页和页面置换。
- 多核调度与页表并发修改、跨核 TLB 同步、引用计数原子化。
- 文件映射与页缓存、完整的 Linux COW 并发路径、信号和更丰富的进程间通信。
- 大规模压力下的性能对照和内存不足故障注入；当前专项测试主要针对单核功能、权限及回收。

### AI协作开发的经验

本次实验首先按教师接口实现基础功能，遇到 GCC 编译错误、SLOB 内存回收失败、用户除零用例优化差异时，从编译日志、运行输出和反汇编分别定位。基础满分后复制独立目录实现 Challenge，避免破坏已验证版本。双重 GDB 中以实际指令地址、QEMU 源码行与 CSR 数据为准，不机械照搬教师视频。COW 专项测试又发现基础评分未暴露的内核写入异常，最终通过 grep、addr2line 和真实测试闭环验证。

AI 适合辅助规范化接口、生成候选实现及解释日志，但代码是否真正保存、是否进入编译产物、是否符合权限边界，必须使用本地工具验证。此次日志遗漏就是这一点的具体例证。

### 实验结论

本次实验在 Lab2 物理内存管理、Lab3 中断与异常处理以及 Lab4 内核线程管理的基础上，完成了用户程序装载、系统调用、用户进程复制与进程生命周期管理，实现了从内核线程到独立用户进程的功能扩展。最终 COW 版本通过课程提供的全部 13 项测试，评分达到 130/130。

分支任务通过客户机 GDB 与宿主机 GDB 的联合调试，跟踪了 ecall 指令翻译、异常进入、sret 指令翻译及特权级恢复的完整路径。用户程序从地址 0x8001e0 发起系统调用，经内核处理后成功返回 0x8001e4，验证了 U 态与 S 态之间的正确切换，并加深了对 QEMU TCG 与 RISC-V Sv39 地址翻译之间关系的理解。

Challenge 通过 PTE_COW 软件标志位、共享物理页、写入缺页处理及单引用优化实现写时复制，并解决了内核写入 COW 用户页的权限问题。五项功能专项测试及一项只读保护测试全部通过，两组测试均通过内存回收检查。

实际运行日志记录了 1536 次共享映射事件、10 次物理页复制、10 次单引用页面复用和 1 次内核主动解除 COW 的记录，验证了共享、延迟复制、权限恢复及内核写回路径。其中单引用优化避免了额外 40 KiB 的页面复制，体现了根据物理页引用状态进行动态资源管理的优势。

通过本次实验，进一步理解了虚拟内存、特权级切换、进程调度、资源回收与内存保护之间的联系，并掌握了利用系统日志、反汇编、双重 GDB 和专项测试定位操作系统故障的方法。
