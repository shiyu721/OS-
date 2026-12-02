# Lab5 实验提示词

以下为报告中根据实际开发过程整理的最终提示词，与 report.md 保持一致。

## 功能模块一：系统调用与用户态陷阱返回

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

## 功能模块二：第一个用户程序的创建与装载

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

## 功能模块三：用户进程复制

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
- copy_thread()：将父 trapframe 复制到子内核栈顶部，子 a0 置 0；用户进程恢复传入的用户 sp，内核线程且 stack 为零时使用子内核栈顶。设置 context.ra 为 forkret，context.sp 指向新 trapframe，保证首次调度进入异常返回路径，而父进程从 do_fork() 获得子 PID。
- dup_mmap()：遍历原 VMA 链表，按原区间和 vm_flags 创建新 VMA，使用 insert_vma_struct() 保持有序，调用 copy_range(..., 0) 复制有效页。遇到失败返回错误，由上层回滚已完成的地址空间复制。
- copy_range()：检查起止地址页对齐且属于合法用户范围。调用 get_pte(from, start, 0)，不为父进程创建页表；缺少页表时跳过对应未映射范围，只有有效 PTE 才处理。普通复制模式分配新物理页，复制 PGSIZE 字节并以原 PTE_USER 权限建立子映射；share 为真时复用原页。page_insert() 负责引用计数，映射失败时释放尚未映射的新页并返回错误，已建立映射交给上层清理。
- 验收：父子 fork 返回值分别为子 PID 和 0；普通 fork 的数据互不影响；exit、forktest 等课程用例通过，子进程退出后物理页、页表、内核栈和 PCB 得到回收，init 空闲页数检查通过。
````

## 功能模块四：进程退出、等待与控制

````text
[PROMPT]
实现 uCore RISC-V Lab5 的进程退出、等待、让出和终止功能，填写 kern/process/proc.c 中 Lab5 function4 对应区域，并与 function2 的 do_wait() 衔接。沿用已有调度器、进程链表、哈希表和系统调用接口。明确地址空间释放与 PCB/内核栈最终回收的两个阶段，避免释放当前仍在使用的内核栈。

[RELY]
数据结构和宏：struct proc_struct、struct mm_struct、current、idleproc、initproc、parent、cptr、optr、yptr、PROC_ZOMBIE、PROC_SLEEPING、WT_CHILD、WT_INTERRUPTED、PF_EXITING、E_KILLED、E_BAD_PROC、E_INVAL、boot_pgdir_pa。
已有函数：release_current_mm()（本模块辅助函数）、activate_pgdir()、mm_count_dec()、exit_mmap()、put_pgdir()、mm_destroy()、find_proc()、wakeup_proc()、schedule()、unhash_proc()、remove_links()、put_kstack()、kfree()、proc_user_mem_check()、local_intr_save/restore()。

[GUARANTEE]
- 实现 static void release_current_mm(void) 和 int do_exit(int error_code)。
- 实现 int do_wait(int pid, int *code_store)、int do_yield(void)、int do_kill(int pid)。
- 保持系统调用返回值、进程状态、父子链关系及资源所有权一致；COW 版本另行适配内核写用户空间的操作。

[SPECIFICATION]
- release_current_mm()：若 current->mm 非空，先解除 current 对 mm 的关联并切换到 boot_pgdir_pa，避免 CPU 继续使用将被释放的根页表。减少 mm 引用，最后一个引用消失时调用 exit_mmap()、put_pgdir()、mm_destroy()；共享 mm 仍有引用时不得释放。
- do_exit()：禁止 idleproc 或 initproc 正常退出。释放地址空间后保存并关闭本地中断，将进程置为 PROC_ZOMBIE，记录 error_code；若父进程处于 WT_CHILD 等待则唤醒。逐个将子进程迁移到 initproc 的子链表，维护 parent/cptr/optr/yptr 双向关系，若收养的子进程已是僵尸则唤醒正在等待的 initproc。调用 schedule() 放弃 CPU，僵尸进程不应重新恢复执行；不能在此释放自己的 PCB 或内核栈。
- do_wait()：拒绝负 PID；非空 code_store 必须通过可写用户缓冲区检查，允许内核调用使用合法内核地址。循环检查 PF_EXITING 并处理终止请求。pid 非零时仅允许等待自己的指定子进程；pid 为零时扫描任意已退出子进程。无符合条件的子进程返回 -E_BAD_PROC；存在子进程但均未退出时将 current 置为 PROC_SLEEPING、wait_state 置 WT_CHILD 并调度，恢复后重新检查条件。找到僵尸后先写回退出码，再解除哈希和进程链关系，恢复中断状态后释放其内核栈与 PCB，返回 0。基础版本使用经过校验的直接写入；Challenge 改用 copy_to_user()，失败时保留僵尸供后续回收。
- do_yield()：只设置 current->need_resched=1 并返回 0，由合适的调度点完成实际切换，不在包装函数内释放任何资源。
- do_kill()：在本地中断保护下查找 PID；不存在、initproc、僵尸或已标记退出的目标返回 -E_INVAL。合法目标设置 PF_EXITING，若 wait_state 含 WT_INTERRUPTED 则唤醒，使其在后续安全执行点处理终止请求。恢复进入临界区前的中断状态，不直接销毁目标当前使用的栈或页表。
- 验收：exit 检查退出码与等待回收，yield 检查主动让出，spin 检查终止和调度，badarg 检查非法参数，forktest 检查大量子进程回收。全部用户进程退出后应通过 init 的空闲物理页与进程数量检查。
````

## 分支任务：双重 GDB 调试 QEMU

````text
[PROMPT]
按照实验指导书完成 Lab5 双重 GDB 分支任务，以本机 QEMU 4.1.1 与 exit 用户程序实际反汇编为准。分别使用客户机 RISC-V GDB 和宿主机 GDB，跟踪一次用户态 ecall 到 sret 的完整流程。不照搬视频地址，不修改内核核心算法，不把预期输出写成实测结果。每一步明确操作的终端及下一处观测点。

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
- 理论与验收：说明 TCG 将 guest 指令转换为宿主机可执行代码并缓存翻译块，Sv39 则负责 guest 虚拟地址到 guest 物理地址的翻译。保留真实截图和断点排错记录，解释实际地址与视频不同的原因；不将缺少截图或未命中的断点描述为已经实测。
````

## Challenge：Copy on Write（写时复制）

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
- 验收：cowtest 验证子写父不变、父写子不变、单引用恢复、多级 fork、waitpid 写回；cowprotect 验证真正只读页写入产生 Store Page Fault，非法进程以 -E_KILLED 退出且父进程数据不变。检查两组测试的内存回收结果，提取 SHARE/COPY/REUSE/KWRITE 实测记录，最后重新 make grade 并确认 130/130。以状态机描述共享、复制、复用和释放；结合 Dirty COW 讨论权限与并发一致性，不把单核权限测试表述为 Linux 原漏洞复现。
````
