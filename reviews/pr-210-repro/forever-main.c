#include "net.h"
#include <arpa/inet.h>
#include <stdio.h>
#include <sys/socket.h>
int main(void)
{
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
	socklen_t al = sizeof a;
	int u = socket(AF_INET, SOCK_DGRAM, 0);
	char err[256];
	if (u < 0 || bind(u, (struct sockaddr *)&a, al) || getsockname(u, (struct sockaddr *)&a, &al)) return 2;
	printf("net_browse: %d\n", net_browse("127.0.0.1", ntohs(a.sin_port), "INST1", err, sizeof err));
	return 0;
}
