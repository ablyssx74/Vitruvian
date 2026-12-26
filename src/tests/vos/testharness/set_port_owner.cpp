#include <OS.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>


int main(void)
{
	port_id port = create_port(1, "semper ad maiora");
	if (port < 0) {
		printf("create_port FAIL\n");
		return 1;
	}

	int fds[2];
	int ready[2];
	if (pipe(fds) != 0 || pipe(ready) != 0) {
		printf("pipe FAIL\n");
		return 1;
	}

	team_id team = fork();

	if (team < 0) {
		printf("fork FAIL\n");
		return 1;
	}

	if (team == 0) {
		// Register with the kernel, then stay alive until the parent has
		// checked the new owner.
		char c = 0;
		close(fds[1]);
		close(ready[0]);
		create_port(1, "child");
		write(ready[1], &c, 1);
		read(fds[0], &c, 1);
		_exit(0);
	}

	close(fds[0]);
	close(ready[1]);
	char c;
	read(ready[0], &c, 1);

	int result = 0;
	port_info info;
	if (set_port_owner(port, team) != B_OK) {
		printf("set_port_owner FAIL\n");
		result = 1;
	} else if (get_port_info(port, &info) != B_OK || info.team != team) {
		printf("get_port_info FAIL\n");
		result = 1;
	}

	close(fds[1]);
	waitpid(team, NULL, 0);
	return result;
}
