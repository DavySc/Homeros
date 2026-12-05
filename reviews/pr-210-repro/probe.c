/* PR 210 review probes: net_browse against a Browser of our own.
   cc -fsanitize=address,undefined ... probe.c src/sql/net.c src/tools/match.c src/uni/uni.c (see run.sh) */
#include "net.h"
#include <arpa/inet.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static long ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }
static void on_chld(int s) { (void)s; }

/* mode 0: answer after delay ms; 1: answer from another socket (another source port); 2: silent */
static int browse(const char *inst, const char *reply, size_t n, int delay, int mode, char *err, long *took)
{
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) }, from;
	socklen_t al = sizeof a, fl = sizeof from;
	int u = socket(AF_INET, SOCK_DGRAM, 0);
	if (u < 0 || bind(u, (struct sockaddr *)&a, al) || getsockname(u, (struct sockaddr *)&a, &al)) exit(2);
	pid_t pid = fork();
	if (!pid) {
		signal(SIGCHLD, SIG_DFL);
		char q[128];
		long k = recvfrom(u, q, sizeof q, 0, (struct sockaddr *)&from, &fl);
		if (getenv("SHOWQ")) { printf("  request %ld bytes:", k); for (long i = 0; i < k; i++) printf(" %02x", (unsigned char)q[i]); puts(""); fflush(stdout); }
		usleep(delay * 1000);
		int out = mode == 1 ? socket(AF_INET, SOCK_DGRAM, 0) : u;
		if (mode != 2 && k > 0) sendto(out, reply, n, 0, (struct sockaddr *)&from, fl);
		_exit(0);
	}
	long t0 = ms();
	int port = net_browse("127.0.0.1", ntohs(a.sin_port), inst, err, 256);
	if (took) *took = ms() - t0;
	close(u);
	kill(pid, SIGKILL), waitpid(pid, NULL, 0);
	return port;
}

static int reply(char *r, const char *text) { size_t n = strlen(text); r[0] = 5, r[1] = (char)n, r[2] = (char)(n >> 8); memcpy(r + 3, text, n); return (int)n + 3; }

int main(int argc, char **argv)
{
	char err[256] = "", r[2048];
	long took;
	const char *what = argc > 1 ? argv[1] : "";
	if (!strcmp(what, "long")) {   /* an instance name longer than the request buffer */
		int len = atoi(argv[2]);
		char inst[128];
		memset(inst, 'A', (size_t)len), inst[len] = 0;
		int n = reply(r, "ServerName;DB1;InstanceName;I;IsClustered;No;Version;16.0.1000.6;tcp;49731;;");
		int p = browse(inst, r, (size_t)n, 0, 0, err, &took);
		printf("long %d: port %d err '%s'\n", len, p, err);
	} else if (!strcmp(what, "eintr")) {   /* a child of the editor ends while the Browser's answer is on its way */
		struct sigaction sa = { .sa_handler = on_chld, .sa_flags = SA_RESTART | SA_NOCLDSTOP };   /* as src/loop/loop.c:117 */
		sigaction(SIGCHLD, &sa, NULL);
		int withchild = atoi(argv[2]);
		if (withchild && !fork()) { usleep(100000); _exit(0); }
		int n = reply(r, "ServerName;DB1;InstanceName;INST1;IsClustered;No;Version;16.0.1000.6;tcp;49731;;");
		int p = browse("INST1", r, (size_t)n, 300, 0, err, &took);
		printf("eintr child=%d: port %d after %ld ms err '%s'\n", withchild, p, took, p < 0 ? err : "");
	} else if (!strcmp(what, "source")) {   /* the answer comes from another port */
		int n = reply(r, "ServerName;DB1;InstanceName;INST1;IsClustered;No;Version;16.0.1000.6;tcp;49731;;");
		int p = browse("INST1", r, (size_t)n, 0, 1, err, &took);
		printf("source: port %d after %ld ms err '%s'\n", p, took, p < 0 ? err : "");
	} else if (!strcmp(what, "time")) {   /* silence, and nothing listening */
		int p = browse("INST1", NULL, 0, 0, 2, err, &took);
		printf("silent: port %d after %ld ms; ", p, took);
		long t0 = ms();
		p = net_browse("127.0.0.1", 1, "INST1", err, sizeof err);
		printf("nothing listens: port %d after %ld ms err '%s'\n", p, ms() - t0, err);
	} else if (!strcmp(what, "shapes")) {
		static const char *t[] = {
			"ServerName;DB1;InstanceName;INST1;IsClustered;No;Version;16.0.1000.6;tcp;49731;np;\\\\DB1\\pipe\\MSSQL$INST1\\sql\\query;;",
			"ServerName;DB1;InstanceName;INST1;IsClustered;No;Version;16.0.1000.6;np;\\\\DB1\\pipe\\MSSQL$INST1\\sql\\query;tcp;49731;;",
			"ServerName;DB1;InstanceName;INST1;IsClustered;No;Version;16.0.1000.6;tcp;0;;",
			"ServerName;DB1;InstanceName;INST1;IsClustered;No;Version;16.0.1000.6;tcp;65536;;",
			"ServerName;DB1;InstanceName;INST1;IsClustered;No;Version;16.0.1000.6;tcp;1433x;;",
			"ServerName;DB1;InstanceName;INST1;IsClustered;No;Version;16.0.1000.6;tcp;99999999999999999999999;;",
			"ServerName;DB1;InstanceName;INST1;IsClustered;No;Version;16.0.1000.6;tcp;;;",
			"ServerName;DB1;InstanceName;INST1;IsClustered;No;Version;16.0.1000.6;tcp;1433",
			"ServerName;tcp;InstanceName;4242;IsClustered;No;Version;16.0.1000.6;tcp;1433;;",
			"ServerName;DB1;InstanceName;tcp;IsClustered;No;Version;16.0.1000.6;np;x;;",
			"ServerName;DB1;InstanceName;INST1;IsClustered;No;Version;16.0.1000.6;TCP;1433;;",
			"" };
		for (size_t i = 0; i < sizeof t / sizeof *t; i++) {
			int n = reply(r, t[i]);
			int p = browse("INST1", r, (size_t)n, 0, 0, err, NULL);
			printf("%-40.40s -> %d %s\n", strlen(t[i]) > 62 ? t[i] + 62 : t[i], p, p < 0 ? err : "");
		}
		/* the largest reply MC-SQLR allows (1,024 bytes of text), and one past our buffer */
		for (int big = 1024; big <= 1500; big += 476) {
			char text[1600];
			int k = snprintf(text, sizeof text, "ServerName;");
			while (k < big - 60) text[k++] = 'S';
			snprintf(text + k, sizeof text - (size_t)k, ";InstanceName;INST1;IsClustered;No;Version;16.0;tcp;49731;;");
			int n = reply(r, text);
			int p = browse("INST1", r, (size_t)n, 0, 0, err, NULL);
			printf("reply of %d bytes -> %d %s\n", n, p, p < 0 ? err : "");
		}
	} else if (!strcmp(what, "fuzz")) {   /* random and mutated replies; ASan and UBSan watch */
		int N = atoi(argv[2]), ports = 0;
		srand((unsigned)atoi(argv[3]));
		const char *base = "ServerName;DB1;InstanceName;INST1;IsClustered;No;Version;16.0.1000.6;np;\\\\DB1\\pipe\\x;tcp;49731;;";
		for (int i = 0; i < N; i++) {
			int n = reply(r, base);
			int kind = rand() % 4;
			if (kind == 0) { n = rand() % 1300; for (int j = 0; j < n; j++) r[j] = (char)rand(); if (n) r[0] = 5; }
			else for (int j = rand() % 6; j >= 0; j--) {
				int at = rand() % n;
				switch (rand() % 4) {
				case 0: r[at] = (char)rand(); break;
				case 1: r[at] = ';'; break;
				case 2: n = at + 1; break;
				case 3: r[at] = "tcp;0123456789"[rand() % 14]; break;
				}
			}
			ports += browse("INST1", r, (size_t)n, 0, 0, err, NULL) > 0;
		}
		printf("fuzz: %d replies, %d gave a port, no sanitizer report\n", N, ports);
	}
	return 0;
}
