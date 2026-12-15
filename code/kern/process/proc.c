#include <proc.h>
#include <kmalloc.h>
#include <string.h>
#include <sync.h>
#include <pmm.h>
#include <error.h>
#include <sched.h>
#include <elf.h>
#include <vmm.h>
#include <trap.h>
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <unistd.h>

/* ------------- process/thread mechanism design&implementation -------------
(an simplified Linux process/thread mechanism )
introduction:
  ucore implements a simple process/thread mechanism. process contains the independent memory sapce, at least one threads
for execution, the kernel data(for management), processor state (for context switch), files(in lab6), etc. ucore needs to
manage all these details efficiently. In ucore, a thread is just a special kind of process(share process's memory).
------------------------------
process state       :     meaning               -- reason
    PROC_UNINIT     :   uninitialized           -- alloc_proc
    PROC_SLEEPING   :   sleeping                -- try_free_pages, do_wait, do_sleep
    PROC_RUNNABLE   :   runnable(maybe running) -- proc_init, wakeup_proc,
    PROC_ZOMBIE     :   almost dead             -- do_exit

-----------------------------
process state changing:

  alloc_proc                                 RUNNING
      +                                   +--<----<--+
      +                                   + proc_run +
      V                                   +-->---->--+
PROC_UNINIT -- proc_init/wakeup_proc --> PROC_RUNNABLE -- try_free_pages/do_wait/do_sleep --> PROC_SLEEPING --
                                           A      +                                                           +
                                           |      +--- do_exit --> PROC_ZOMBIE                                +
                                           +                                                                  +
                                           -----------------------wakeup_proc----------------------------------
-----------------------------
process relations
parent:           proc->parent  (proc is children)
children:         proc->cptr    (proc is parent)
older sibling:    proc->optr    (proc is younger sibling)
younger sibling:  proc->yptr    (proc is older sibling)
-----------------------------
related syscall for process:
SYS_exit        : process exit,                           -->do_exit
SYS_fork        : create child process, dup mm            -->do_fork-->wakeup_proc
SYS_wait        : wait process                            -->do_wait
SYS_exec        : after fork, process execute a program   -->load a program and refresh the mm
SYS_clone       : create child thread                     -->do_fork-->wakeup_proc
SYS_yield       : process flag itself need resecheduling, -- proc->need_sched=1, then scheduler will rescheule this process
SYS_sleep       : process sleep                           -->do_sleep
SYS_kill        : kill process                            -->do_kill-->proc->flags |= PF_EXITING
                                                                 -->wakeup_proc-->do_wait-->do_exit
SYS_getpid      : get the process's pid

*/

// the process set's list
list_entry_t proc_list;

#define HASH_SHIFT 10
#define HASH_LIST_SIZE (1 << HASH_SHIFT)
#define pid_hashfn(x) (hash32(x, HASH_SHIFT))

// has list for process set based on pid
static list_entry_t hash_list[HASH_LIST_SIZE];

// idle proc
struct proc_struct *idleproc = NULL;
// init proc
struct proc_struct *initproc = NULL;
// current proc
struct proc_struct *current = NULL;

static int nr_process = 0;

void kernel_thread_entry(void);
void forkrets(struct trapframe *tf);
void switch_to(struct context *from, struct context *to);

//lab4 请补充你在lab4中的代码
#include <riscv.h>
#include <sbi.h>
static void activate_pgdir(uintptr_t pa)
{
    write_csr(satp, ((uintptr_t)SATP_MODE_SV39 << 60) | (pa >> PGSHIFT));
    asm volatile("sfence.vma" ::: "memory");
}

void proc_run(struct proc_struct *proc)
{
    if (proc != current) {
        bool intr_flag;
        local_intr_save(intr_flag);
        struct proc_struct *prev = current;
        current = proc;
        activate_pgdir(proc->pgdir);
        switch_to(&prev->context, &proc->context);
        local_intr_restore(intr_flag);
    }
}

//lab5 function2 2411846 update alloc_proc
//lab6 function1-1 2411564 update alloc_proc
static struct proc_struct *alloc_proc(void)
{
    struct proc_struct *proc = kmalloc(sizeof(*proc));
    if (proc != NULL) {
        memset(proc, 0, sizeof(*proc));
        proc->state = PROC_UNINIT;
        proc->pid = -1;
        proc->pgdir = boot_pgdir_pa;
        list_init(&proc->list_link);
        list_init(&proc->hash_link);
        proc->rq = NULL;
        list_init(&proc->run_link);
        proc->time_slice = 0;
        skew_heap_init(&proc->lab6_run_pool);
        proc->lab6_stride = 0;
        proc->lab6_priority = 1;
        // lab6 Challenge 1: initial CPU-burst estimate (ticks).
        proc->challenge_estimate = MAX_TIME_SLICE;
    }
    return proc;
}


// set_proc_name - set the name of proc
char *
set_proc_name(struct proc_struct *proc, const char *name)
{
    memset(proc->name, 0, sizeof(proc->name));
    return memcpy(proc->name, name, PROC_NAME_LEN);
}

// get_proc_name - get the name of proc
char *
get_proc_name(struct proc_struct *proc)
{
    static char name[PROC_NAME_LEN + 1];
    memset(name, 0, sizeof(name));
    return memcpy(name, proc->name, PROC_NAME_LEN);
}

// set_links - set the relation links of process
static void
set_links(struct proc_struct *proc)
{
    list_add(&proc_list, &(proc->list_link));
    proc->yptr = NULL;
    if ((proc->optr = proc->parent->cptr) != NULL)
    {
        proc->optr->yptr = proc;
    }
    proc->parent->cptr = proc;
    nr_process++;
}

// remove_links - clean the relation links of process
static void
remove_links(struct proc_struct *proc)
{
    list_del(&(proc->list_link));
    if (proc->optr != NULL)
    {
        proc->optr->yptr = proc->yptr;
    }
    if (proc->yptr != NULL)
    {
        proc->yptr->optr = proc->optr;
    }
    else
    {
        proc->parent->cptr = proc->optr;
    }
    nr_process--;
}

// get_pid - alloc a unique pid for process
static int
get_pid(void)
{
    static_assert(MAX_PID > MAX_PROCESS);
    struct proc_struct *proc;
    list_entry_t *list = &proc_list, *le;
    static int next_safe = MAX_PID, last_pid = MAX_PID;
    if (++last_pid >= MAX_PID)
    {
        last_pid = 1;
        goto inside;
    }
    if (last_pid >= next_safe)
    {
    inside:
        next_safe = MAX_PID;
    repeat:
        le = list;
        while ((le = list_next(le)) != list)
        {
            proc = le2proc(le, list_link);
            if (proc->pid == last_pid)
            {
                if (++last_pid >= next_safe)
                {
                    if (last_pid >= MAX_PID)
                    {
                        last_pid = 1;
                    }
                    next_safe = MAX_PID;
                    goto repeat;
                }
            }
            else if (proc->pid > last_pid && next_safe > proc->pid)
            {
                next_safe = proc->pid;
            }
        }
    }
    return last_pid;
}






// forkret -- the first kernel entry point of a new thread/process
// NOTE: the addr of forkret is setted in copy_thread function
//       after switch_to, the current proc will execute here.
static void
forkret(void)
{
    forkrets(current->tf);
}

// hash_proc - add proc into proc hash_list
static void
hash_proc(struct proc_struct *proc)
{
    list_add(hash_list + pid_hashfn(proc->pid), &(proc->hash_link));
}

// unhash_proc - delete proc from proc hash_list
static void
unhash_proc(struct proc_struct *proc)
{
    list_del(&(proc->hash_link));
}

// find_proc - find proc frome proc hash_list according to pid
struct proc_struct *
find_proc(int pid)
{
    if (0 < pid && pid < MAX_PID)
    {
        list_entry_t *list = hash_list + pid_hashfn(pid), *le = list;
        while ((le = list_next(le)) != list)
        {
            struct proc_struct *proc = le2proc(le, hash_link);
            if (proc->pid == pid)
            {
                return proc;
            }
        }
    }
    return NULL;
}

//lab5 function2 2411846 update kernel_thread
int kernel_thread(int (*fn)(void *), void *arg, uint32_t clone_flags)
{
    struct trapframe tf;
    memset(&tf, 0, sizeof(tf));
    tf.gpr.s0 = (uintptr_t)fn;
    tf.gpr.s1 = (uintptr_t)arg;
    tf.status = SSTATUS_SPP | SSTATUS_SPIE | SSTATUS_SUM;
    tf.epc = (uintptr_t)kernel_thread_entry;
    return do_fork(clone_flags | CLONE_VM, 0, &tf);
}


// setup_kstack - alloc pages with size KSTACKPAGE as process kernel stack
static int
setup_kstack(struct proc_struct *proc)
{
    struct Page *page = alloc_pages(KSTACKPAGE);
    if (page != NULL)
    {
        proc->kstack = (uintptr_t)page2kva(page);
        return 0;
    }
    return -E_NO_MEM;
}

// put_kstack - free the memory space of process kernel stack
static void
put_kstack(struct proc_struct *proc)
{
    free_pages(kva2page((void *)(proc->kstack)), KSTACKPAGE);
}

// setup_pgdir - alloc one page as PDT
static int
setup_pgdir(struct mm_struct *mm)
{
    struct Page *page;
    if ((page = alloc_page()) == NULL)
    {
        return -E_NO_MEM;
    }
    pde_t *pgdir = page2kva(page);
    memcpy(pgdir, boot_pgdir_va, PGSIZE);

    mm->pgdir = pgdir;
    return 0;
}

// put_pgdir - free the memory space of PDT
static void
put_pgdir(struct mm_struct *mm)
{
    free_page(kva2page(mm->pgdir));
}

//lab5 function3 2411846 update copy_mm
static int copy_mm(uint32_t clone_flags, struct proc_struct *proc)
{
    struct mm_struct *old = current->mm;
    if (old == NULL)
        return 0;

    struct mm_struct *mm = old;
    if (!(clone_flags & CLONE_VM)) {
        mm = mm_create();
        if (mm == NULL)
            return -E_NO_MEM;
        int ret = setup_pgdir(mm);
        if (ret != 0) {
            mm_destroy(mm);
            return ret;
        }
        lock_mm(old);
        ret = dup_mmap(mm, old);
        unlock_mm(old);
        if (ret != 0) {
            exit_mmap(mm);
            put_pgdir(mm);
            mm_destroy(mm);
            return ret;
        }
    }
    mm_count_inc(mm);
    proc->mm = mm;
    proc->pgdir = PADDR(mm->pgdir);
    return 0;
}

static void copy_thread(struct proc_struct *proc, uintptr_t stack, struct trapframe *tf)
{
    uintptr_t top = proc->kstack + KSTACKSIZE;
    proc->tf = (struct trapframe *)top - 1;
    *proc->tf = *tf;
    proc->tf->gpr.a0 = 0;
    proc->tf->gpr.sp = trap_in_kernel(tf) && stack == 0 ? top : stack;
    proc->context.ra = (uintptr_t)forkret;
    proc->context.sp = (uintptr_t)proc->tf;
}



//lab5 function2 2411846
static int load_icode(const unsigned char *binary, size_t size)
{
    struct elfhdr elf;
    if (size < sizeof(elf))
        return -E_INVAL_ELF;
    memcpy(&elf, binary, sizeof(elf));
    if (elf.e_magic != ELF_MAGIC || elf.e_elf[0] != 2 || elf.e_elf[1] != 1 ||
        elf.e_machine != 243 || elf.e_phentsize != sizeof(struct proghdr) ||
        elf.e_phoff > size ||
        elf.e_phnum > (size - elf.e_phoff) / sizeof(struct proghdr))
        return -E_INVAL_ELF;

    struct mm_struct *mm = mm_create();
    if (mm == NULL)
        return -E_NO_MEM;
    int ret = setup_pgdir(mm);
    if (ret != 0)
        goto destroy;

    bool entry_valid = 0;
    for (size_t i = 0; i < elf.e_phnum; i++) {
        struct proghdr ph;
        memcpy(&ph, binary + elf.e_phoff + i * sizeof(ph), sizeof(ph));
        if (ph.p_type != ELF_PT_LOAD)
            continue;
        ret = -E_INVAL_ELF;
        if (ph.p_filesz > ph.p_memsz || ph.p_offset > size ||
            ph.p_filesz > size - ph.p_offset)
            goto unmap;
        if (ph.p_memsz == 0)
            continue;
        uintptr_t stack_base = USTACKTOP - USTACKSIZE;
        if (ph.p_va >= stack_base || ph.p_memsz > stack_base - ph.p_va ||
            !USER_ACCESS(ph.p_va, ph.p_va + ph.p_memsz))
            goto unmap;

        uint32_t flags = 0, perm = PTE_U;
        if (ph.p_flags & ELF_PF_R) {
            flags |= VM_READ;
            perm |= PTE_R;
        }
        if (ph.p_flags & ELF_PF_W) {
            flags |= VM_WRITE | VM_READ;
            perm |= PTE_W | PTE_R;
        }
        if (ph.p_flags & ELF_PF_X) {
            flags |= VM_EXEC;
            perm |= PTE_X;
            if (elf.e_entry >= ph.p_va && elf.e_entry < ph.p_va + ph.p_memsz)
                entry_valid = 1;
        }
        if (flags == 0)
            goto unmap;

        uintptr_t file_end = ph.p_va + ph.p_filesz;
        uintptr_t mem_end = ph.p_va + ph.p_memsz;
        struct vma_struct *run = NULL;
        for (uintptr_t va = ROUNDDOWN(ph.p_va, PGSIZE); va < mem_end; va += PGSIZE) {
            pte_t *pte;
            struct Page *page = get_page(mm->pgdir, va, &pte);
            if (page != NULL) {
                // Neighboring ELF segments can share a page at their boundary.
                find_vma(mm, va)->vm_flags |= flags;
                ret = page_insert(mm->pgdir, page, va, (*pte & PTE_USER) | perm);
                if (ret != 0)
                    goto unmap;
                run = NULL;
            } else {
                if (run == NULL) {
                    ret = mm_map(mm, va, PGSIZE, flags, &run);
                    if (ret != 0)
                        goto unmap;
                } else {
                    run->vm_end = va + PGSIZE;
                }
                page = pgdir_alloc_page(mm->pgdir, va, perm);
                if (page == NULL) {
                    ret = -E_NO_MEM;
                    goto unmap;
                }
                memset(page2kva(page), 0, PGSIZE);
            }
            char *dst = page2kva(page);
            uintptr_t start = va < ph.p_va ? ph.p_va : va;
            uintptr_t limit = va + PGSIZE < file_end ? va + PGSIZE : file_end;
            if (start < limit)
                memcpy(dst + (start - va), binary + ph.p_offset + (start - ph.p_va),
                       limit - start);
            uintptr_t zero_start = start > file_end ? start : file_end;
            uintptr_t zero_end = va + PGSIZE < mem_end ? va + PGSIZE : mem_end;
            if (zero_start < zero_end)
                memset(dst + (zero_start - va), 0, zero_end - zero_start);
        }
    }
    if (!entry_valid) {
        ret = -E_INVAL_ELF;
        goto unmap;
    }

    uintptr_t stack_base = USTACKTOP - USTACKSIZE;
    ret = mm_map(mm, stack_base, USTACKSIZE, VM_READ | VM_WRITE | VM_STACK, NULL);
    if (ret != 0)
        goto unmap;
    for (uintptr_t va = stack_base + PGSIZE; va < USTACKTOP; va += PGSIZE) {
        struct Page *page = pgdir_alloc_page(mm->pgdir, va, PTE_U | PTE_R | PTE_W);
        if (page == NULL) {
            ret = -E_NO_MEM;
            goto unmap;
        }
        memset(page2kva(page), 0, PGSIZE);
    }

    struct mm_struct *old = current->mm;
    mm_count_inc(mm);
    current->mm = mm;
    current->pgdir = PADDR(mm->pgdir);
    activate_pgdir(current->pgdir);
    asm volatile("fence.i" ::: "memory");
    if (old != NULL && mm_count_dec(old) == 0) {
        exit_mmap(old);
        put_pgdir(old);
        mm_destroy(old);
    }

    struct trapframe *tf = current->tf;
    memset(tf, 0, sizeof(*tf));
    tf->gpr.sp = USTACKTOP;
    tf->epc = elf.e_entry;
    tf->status = SSTATUS_SPIE | SSTATUS_SUM;
    return 0;

unmap:
    exit_mmap(mm);
    put_pgdir(mm);
destroy:
    mm_destroy(mm);
    return ret;
}

static bool proc_user_mem_check(const void *ptr,
                                size_t len,
                                bool write)
{
    struct mm_struct *mm = current->mm;
    uintptr_t start = (uintptr_t)ptr;

    if (len == 0)
        return 1;

    if (len > (uintptr_t)-1 - start ||
        !user_mem_check(mm, start, len, write))
        return 0;

    if (mm != NULL) {

        uintptr_t end = start + len;

        for (uintptr_t addr = ROUNDDOWN(start, PGSIZE);
             addr < end;
             addr += PGSIZE) {

            pte_t *pte = get_pte(mm->pgdir, addr, 0);

            if (pte == NULL ||
                (*pte & (PTE_V | PTE_U)) !=
                (PTE_V | PTE_U))
                return 0;

            if (write) {

                // A writable page or a valid COW page.
                if (!(*pte & PTE_W) &&
                    ((*pte & (PTE_R | PTE_COW)) !=
                     (PTE_R | PTE_COW)))
                    return 0;

            } else {

                if (!(*pte & PTE_R))
                    return 0;
            }
        }
    }

    return 1;
}

int do_execve(const char *name, size_t len, unsigned char *binary, size_t size)
{
    char local_name[PROC_NAME_LEN + 1] = {0};
    if (len > PROC_NAME_LEN)
        len = PROC_NAME_LEN;
    if ((len != 0 && !proc_user_mem_check(name, len, 0)) ||
        !proc_user_mem_check(binary, size, 0))
        return -E_INVAL;
    if (len != 0)
        memcpy(local_name, name, len);

    int ret = load_icode(binary, size);
    if (ret == 0)
        set_proc_name(current, local_name);
    return ret;
}

//lab5 function3 2411846
int do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf)
{
    if (nr_process >= MAX_PROCESS)
        return -E_NO_FREE_PROC;

    struct proc_struct *proc = alloc_proc();
    if (proc == NULL)
        return -E_NO_MEM;
    int ret = setup_kstack(proc);
    if (ret != 0)
        goto free_proc;
    ret = copy_mm(clone_flags, proc);
    if (ret != 0)
        goto free_stack;

    copy_thread(proc, stack, tf);
    proc->parent = current;
    bool intr_flag;
    local_intr_save(intr_flag);
    int pid = proc->pid = get_pid();
    hash_proc(proc);
    set_links(proc);
    wakeup_proc(proc);
    local_intr_restore(intr_flag);
    return pid;

free_stack:
    put_kstack(proc);
free_proc:
    kfree(proc);
    return ret;
}


//lab5 function4 2411690
static void release_current_mm(void)
{
    struct mm_struct *mm = current->mm;
    if (mm != NULL) {
        current->mm = NULL;
        current->pgdir = boot_pgdir_pa;
        activate_pgdir(boot_pgdir_pa);
        if (mm_count_dec(mm) == 0) {
            exit_mmap(mm);
            put_pgdir(mm);
            mm_destroy(mm);
        }
    }
}

int do_exit(int error_code)
{
    if (current == idleproc || current == initproc)
        panic("cannot exit idle or init");

    release_current_mm();
    bool intr_flag;
    local_intr_save(intr_flag);
    current->state = PROC_ZOMBIE;
    current->exit_code = error_code;
    if (current->parent->wait_state == WT_CHILD)
        wakeup_proc(current->parent);

    while (current->cptr != NULL) {
        struct proc_struct *child = current->cptr;
        current->cptr = child->optr;
        if (current->cptr != NULL)
            current->cptr->yptr = NULL;
        child->parent = initproc;
        child->yptr = NULL;
        child->optr = initproc->cptr;
        if (initproc->cptr != NULL)
            initproc->cptr->yptr = child;
        initproc->cptr = child;
        if (child->state == PROC_ZOMBIE && initproc->wait_state == WT_CHILD)
            wakeup_proc(initproc);
    }
    schedule();
    local_intr_restore(intr_flag);
    panic("zombie process resumed");
}

int do_yield(void)
{
    current->need_resched = 1;
    return 0;
}

int do_kill(int pid)
{
    bool intr_flag;
    local_intr_save(intr_flag);
    struct proc_struct *proc = find_proc(pid);
    int ret = -E_INVAL;
    if (proc != NULL && proc != initproc && proc->state != PROC_ZOMBIE &&
        !(proc->flags & PF_EXITING)) {
        proc->flags |= PF_EXITING;
        if (proc->wait_state & WT_INTERRUPTED)
            wakeup_proc(proc);
        ret = 0;
    }
    local_intr_restore(intr_flag);
    return ret;
}

#define __KERNEL_EXECVE(name, binary, size) ({           \
    cprintf("kernel_execve: pid = %d, name = \"%s\".\n", \
            current->pid, name);                         \
    kernel_execve(name, binary, (size_t)(size));         \
})

#define KERNEL_EXECVE(x) ({                                    \
    extern unsigned char _binary_obj___user_##x##_out_start[], \
        _binary_obj___user_##x##_out_size[];                   \
    __KERNEL_EXECVE(#x, _binary_obj___user_##x##_out_start,    \
                    _binary_obj___user_##x##_out_size);        \
})

#define __KERNEL_EXECVE2(x, xstart, xsize) ({   \
    extern unsigned char xstart[], xsize[];     \
    __KERNEL_EXECVE(#x, xstart, (size_t)xsize); \
})

#define KERNEL_EXECVE2(x, xstart, xsize) __KERNEL_EXECVE2(x, xstart, xsize)

//lab5 function2 2411846
int do_wait(int pid, int *code_store)
{
    if (pid < 0)
        return -E_BAD_PROC;
    if (code_store != NULL &&
        !proc_user_mem_check(code_store, sizeof(*code_store), 1))
        return -E_INVAL;

    for (;;) {
        bool intr_flag;
        local_intr_save(intr_flag);
        if (current->flags & PF_EXITING)
            do_exit(-E_KILLED);

        struct proc_struct *child = current->cptr;
        if (pid != 0) {
            child = find_proc(pid);
            if (child != NULL && child->parent != current)
                child = NULL;
        }
        if (child == NULL) {
            local_intr_restore(intr_flag);
            return -E_BAD_PROC;
        }
        if (pid == 0) {
            while (child != NULL && child->state != PROC_ZOMBIE)
                child = child->optr;
        }
        if (child != NULL && child->state == PROC_ZOMBIE) {
// lab5 Challenge 2411690: safely write the exit code to user memory
if (code_store != NULL) {
    if (!copy_to_user(current->mm,
                      code_store,
                      &child->exit_code,
                      sizeof(*code_store))) {
        local_intr_restore(intr_flag);
        return -E_INVAL;
    }
}
            unhash_proc(child);
            remove_links(child);
            local_intr_restore(intr_flag);
            put_kstack(child);
            kfree(child);
            return 0;
        }
        current->state = PROC_SLEEPING;
        current->wait_state = WT_CHILD;
        schedule();
        local_intr_restore(intr_flag);
    }
}

static int kernel_execve(const char *name, unsigned char *binary, size_t size)
{
    struct trapframe tf;
    struct trapframe *old = current->tf;
    current->tf = &tf;
    int ret = do_execve(name, strlen(name), binary, size);
    if (ret == 0) {
        clear_csr(sstatus, SSTATUS_SIE);
        current->tf = NULL;
        // Abandon the active C stack before copying the frame to its final slot.
        // Copy backwards because the source may overlap the destination.
        uintptr_t top = current->kstack + KSTACKSIZE;
        asm volatile (
            "mv sp, %[top]\n"
            "mv t0, %[src]\n"
            "addi sp, sp, -288\n"
            "addi t0, t0, 288\n"
            "mv t1, %[top]\n"
            "li t2, 36\n"
            "1: addi t0, t0, -8\n"
            "addi t1, t1, -8\n"
            "ld t3, 0(t0)\n"
            "sd t3, 0(t1)\n"
            "addi t2, t2, -1\n"
            "bnez t2, 1b\n"
            "mv a0, sp\n"
            "j forkrets\n"
            : : [top] "r" (top), [src] "r" (&tf)
            : "t0", "t1", "t2", "t3", "a0", "memory");
        __builtin_unreachable();
    }
    current->tf = old;
    return ret;
}

static int user_main(void *arg)
{
#ifdef TEST
    return KERNEL_EXECVE2(TEST, TESTSTART, TESTSIZE);
#else
    return KERNEL_EXECVE(priority);
#endif
}

static int init_main(void *arg)
{
    size_t free_before = nr_free_pages();
    int pid = kernel_thread(user_main, NULL, 0);
    if (pid < 0)
        panic("create user_main failed: %e", pid);

    while (do_wait(0, NULL) == 0) {
        // Reap every child, including orphans adopted by init.
    }
    cprintf("all user-mode processes have quit.\n");
    assert(initproc->cptr == NULL && nr_process == 2);
    assert(nr_free_pages() == free_before);
    cprintf("init check memory pass.\n");
    sbi_shutdown();
    return 0;
}

void proc_init(void)
{
    static const char idle_name[PROC_NAME_LEN + 1] = "idle";
    static const char init_name[PROC_NAME_LEN + 1] = "init";

    list_init(&proc_list);
    for (size_t i = 0; i < HASH_LIST_SIZE; i++)
        list_init(&hash_list[i]);

    idleproc = alloc_proc();
    assert(idleproc != NULL);
    idleproc->pid = 0;
    idleproc->state = PROC_RUNNABLE;
    idleproc->kstack = (uintptr_t)bootstack;
    idleproc->need_resched = 1;
    set_proc_name(idleproc, idle_name);
    nr_process = 1;
    current = idleproc;

    int pid = kernel_thread(init_main, NULL, 0);
    assert(pid > 0);
    initproc = find_proc(pid);
    assert(initproc != NULL && initproc->pid == 1);
    set_proc_name(initproc, init_name);
}

void cpu_idle(void)
{
    while (1) {
        if (current->need_resched)
            schedule();
    }
}

// For lab6, set the process's priority (bigger value will get more CPU time)
void lab6_set_priority(uint32_t priority)
{
    cprintf("set priority to %d\n", priority);
    if (priority == 0)
        current->lab6_priority = 1;
    else
        current->lab6_priority = priority;
}
