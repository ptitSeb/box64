// SPDX-License-Identifier: MIT
#define _GNU_SOURCE
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include <ucontext.h>

// Build with: x86_64-linux-gnu-gcc -O2 -no-pie -Wl,-z,now -pthread test39.c -o test39

// Interrupt a wrapped native read after entering a block through an indirect jump.
// The signal must see a current guest RIP rather than the stale block entry.

extern char direct_entry[], direct_end[], indirect_entry[], indirect_end[];
extern void* direct_worker(void*);
extern void* indirect_worker(void*);
static volatile sig_atomic_t entered, seen;
static volatile uintptr_t observed_ip;

#define WORKER(name, call) \
    ".globl " #name "_worker\n" \
    ".type " #name "_worker,@function\n" \
    #name "_worker:\n" \
    " sub $24,%rsp\n" \
    " lea " #name "_entry(%rip),%rax\n" \
    " jmp *%rax\n" \
    ".globl " #name "_entry\n" \
    #name "_entry:\n" \
    " movl $1,entered(%rip)\n" \
    " mov (%rdi),%edi\n" \
    " mov %rsp,%rsi\n" \
    " mov $1,%edx\n" \
    call \
    ".globl " #name "_end\n" \
    #name "_end:\n" \
    " add $24,%rsp\n" \
    " xor %eax,%eax\n" \
    " ret\n" \
    ".size " #name "_worker,.-" #name "_worker\n"

__asm__(".text\n"
    WORKER(direct, " call read@PLT\n")
    WORKER(indirect, " mov read@GOTPCREL(%rip),%rax\n call *%rax\n"));

static void handler(int sig, siginfo_t* info, void* context)
{
    ucontext_t* uc = context;
    observed_ip = uc->uc_mcontext.gregs[REG_RIP];
    seen = 1;
}

static int check(const char* name, void* (*worker)(void*), char* start, char* end)
{
    int fds[2];
    pthread_t thread;
    entered = seen = 0;
    observed_ip = 0;
    if (pipe(fds) || pthread_create(&thread, NULL, worker, &fds[0]))
        return 1;
    for (int i = 0; !entered && i < 1000; ++i)
        usleep(1000);
    usleep(100000);
    pthread_kill(thread, SIGUSR1);
    for (int i = 0; !seen && i < 1000; ++i)
        usleep(1000);
    if (write(fds[1], "x", 1) != 1)
        return 1;
    pthread_join(thread, NULL);
    close(fds[0]);
    close(fds[1]);
    int stale = observed_ip >= (uintptr_t)start && observed_ip < (uintptr_t)end;
    printf("%s: signal=%d current RIP=%d\n", name, seen, !stale);
    return !seen || stale;
}

int main(void)
{
    struct sigaction sa = {.sa_sigaction = handler, .sa_flags = SA_SIGINFO | SA_RESTART};
    sigemptyset(&sa.sa_mask);
    if (sigaction(SIGUSR1, &sa, NULL))
        return 1;
    int ret = check("direct", direct_worker, direct_entry, direct_end);
    ret |= check("indirect", indirect_worker, indirect_entry, indirect_end);
    return ret;
}
