/* What does a GetThreadContext that hangs after an attach wait for? Attach to spin.exe, take events until the
   fourth thread that was there is announced, then suspend all and ask each thread's context from a helper thread;
   if the helper is stuck after 2 s, take debug events one at a time and say after which one it comes back. */
#include <windows.h>
#include <stdio.h>
static HANDLE th[64]; static DWORD id[64]; static int n; static volatile LONG asking = -1, done;
static DWORD WINAPI helper(void *a)
{
	(void)a;
	for (int i = 0; i < n; i += 1) { asking = i; CONTEXT c = {.ContextFlags = CONTEXT_CONTROL}; BOOL ok = GetThreadContext(th[i], &c); printf("ctx %lu %s at %lu\n", id[i], ok ? "ok" : "refused", GetTickCount()), fflush(stdout); }
	done = 1;
	return 0;
}
int main(int argc, char **argv)
{
	STARTUPINFOA start = {.cb = sizeof start}; PROCESS_INFORMATION made; DEBUG_EVENT e;
	if (argc < 2 || !CreateProcessA(NULL, argv[1], NULL, NULL, FALSE, 0, NULL, NULL, &start, &made)) return 2;
	Sleep(500);
	if (!DebugActiveProcess(made.dwProcessId)) return 2;
	int want = argc > 2 ? atoi(argv[2]) : 5;
	while (n < want && WaitForDebugEvent(&e, 2000)) {
		if (e.dwDebugEventCode == CREATE_PROCESS_DEBUG_EVENT) th[n] = e.u.CreateProcessInfo.hThread, id[n++] = e.dwThreadId;
		if (e.dwDebugEventCode == CREATE_THREAD_DEBUG_EVENT) th[n] = e.u.CreateThread.hThread, id[n++] = e.dwThreadId, printf("T %lu start %p\n", e.dwThreadId, (void *)e.u.CreateThread.lpStartAddress);
		if (e.dwDebugEventCode == EXCEPTION_DEBUG_EVENT) printf("early exception %lx of %lu\n", e.u.Exception.ExceptionRecord.ExceptionCode, e.dwThreadId);
		ContinueDebugEvent(e.dwProcessId, e.dwThreadId, DBG_CONTINUE);
	}
	for (int i = 0; i < n; i += 1) SuspendThread(th[i]);
	printf("asking at %lu\n", GetTickCount()), fflush(stdout);
	CreateThread(NULL, 0, helper, NULL, 0, NULL);
	for (int i = 0; i < 200 && !done; i += 1) Sleep(10);
	if (done) { printf("no hang\n"); TerminateProcess(made.hProcess, 0); return 0; }
	printf("HUNG on thread %lu\n", id[asking]), fflush(stdout);
	if (argc > 3) {
		for (int i = 1; i < n - 1; i += 1) ResumeThread(th[i]);
		Sleep(500), printf("the three workers resumed: %s\n", done ? "back" : "still stuck");
		ResumeThread(th[0]);
		Sleep(500), printf("the first thread (the maker of the short-lived ones) resumed: %s\n", done ? "back" : "still stuck"), fflush(stdout);
	}
	for (int k = 0; k < 20 && !done; k += 1) {
		if (!WaitForDebugEvent(&e, 3000)) { printf("no event in 3 s\n"); break; }
		printf("event %lu of thread %lu", e.dwDebugEventCode, e.dwThreadId);
		if (e.dwDebugEventCode == EXCEPTION_DEBUG_EVENT) printf(" exception %lx", e.u.Exception.ExceptionRecord.ExceptionCode);
		if (e.dwDebugEventCode == CREATE_THREAD_DEBUG_EVENT) printf(" start %p", (void *)e.u.CreateThread.lpStartAddress);
		printf("\n"), fflush(stdout);
		Sleep(300);
		printf("  taken, not continued: %s\n", done ? "back" : "still stuck"), fflush(stdout);
		if (done) break;
		ContinueDebugEvent(e.dwProcessId, e.dwThreadId, DBG_CONTINUE);
		Sleep(300);
		printf("  continued: %s\n", done ? "back" : "still stuck"), fflush(stdout);
	}
	printf("end: %s\n", done ? "back" : "STILL STUCK");
	TerminateProcess(made.hProcess, 0);
	return 1;
}
