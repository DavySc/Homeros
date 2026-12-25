#include <signal.h>
#include <unistd.h>
void before(void);
void boom(void);
__asm__(".text\n.globl before\n.type before,@function\nbefore:\n.cfi_startproc\npush %rbx\n.cfi_adjust_cfa_offset 8\nud2\n.cfi_endproc\n"
        ".globl boom\n.type boom,@function\nboom:\n.cfi_startproc\nmovl $0, 0\nret\n.cfi_endproc\n");
__attribute__((noinline)) void stop(void) { write(1, "", 0); }
static void on(int s) { (void)s; stop(); _exit(0); }
int main(void) { signal(SIGSEGV, on); boom(); return 1; }
