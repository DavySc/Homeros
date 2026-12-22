/* tests/test_debug_target.c run on a thread that is not the process's first, as the engine's is in the editor
   (a tracer is a thread: its id is not the process's there).  Built by onthread.sh. */
#include <pthread.h>
int test_main(int argc, char **argv);
static int ac, rc;
static char **av;
static void *run(void *a) { (void)a; rc = test_main(ac, av); return 0; }
int main(int argc, char **argv)
{
	pthread_t t;
	ac = argc, av = argv;
	pthread_create(&t, 0, run, 0), pthread_join(t, 0);
	return rc;
}
