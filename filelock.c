#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t got_sigint = 0;
static long success_count = 0;
static char *stats_file = NULL;
static pid_t my_pid;

void sigint_handler(int sig) {
  (void)sig;
  got_sigint = 1;
}

int is_pid_alive(pid_t pid) {
  if (pid <= 0)
    return 0;
  if (kill(pid, 0) == 0)
    return 1;
  if (errno == ESRCH)
    return 0;
  return 1;
}

pid_t read_lock_pid(const char *lockfile) {
  int fd = open(lockfile, O_RDONLY);
  if (fd < 0) {
    return -1;
  }

  char buf[32];
  ssize_t n = read(fd, buf, sizeof(buf) - 1);
  close(fd);

  if (n <= 0) {
    return -1;
  }
  buf[n] = '\0';

  return (pid_t)atol(buf);
}

int try_acquire_lock(const char *lockfile, pid_t pid) {
  int fd = open(lockfile, O_CREAT | O_EXCL | O_WRONLY, 0644);
  if (fd < 0) {
    if (errno != EEXIST) {
      return -1;
    }
    pid_t owner_pid = read_lock_pid(lockfile);
    if (owner_pid < 0) {
      return 0;
    }
    if (owner_pid > 0 && is_pid_alive(owner_pid)) {
      return 0;
    }

    printf("Сбрасываем лок принудительно. Owner PID: %d, PID: %d", owner_pid, pid);
    unlink(lockfile);
    fd = open(lockfile, O_CREAT | O_EXCL | O_WRONLY, 0644);
    if (fd < 0) {
      if (errno != EEXIST) {
        return -1;
      }
      return 0;
    }
  }

  char pid_str[32];
  int len = snprintf(pid_str, sizeof(pid_str), "%d", pid);
  ssize_t written = write(fd, pid_str, len);
  close(fd);

  if (written != len) {
    unlink(lockfile);
    return -1;
  }

  return 1;
}

int acquire_lock(const char *lockfile) {
  pid_t pid = getpid();
  while (!got_sigint) {
    int result = try_acquire_lock(lockfile, pid);

    if (result == 0) {
      usleep(10000);
      continue;
    }

    return result;
  }
  return -1;
}

int release_lock(const char *lockfile, pid_t my_pid) {
  pid_t owner_pid = read_lock_pid(lockfile);
  if (owner_pid != my_pid) {
    printf("Error. Owner pid: %d, PID: %d\n", owner_pid, my_pid);
    return -1;
  }

  if (unlink(lockfile) != 0) {
    printf("Cannot unlink file. PID: %d\n", my_pid);
    return -1;
  }

  return 0;
}

void write_stats_to_file(const char *path, long count) {
  if (!path)
    return;

  int fd = open(path, O_CREAT | O_WRONLY | O_APPEND, 0644);
  if (fd < 0) {
    return;
  }

  char buf[128];
  int len = snprintf(buf, sizeof(buf), "%s%d: %ld\n", "PID ", my_pid, count);
  write(fd, buf, len);
  close(fd);
}

unsigned int random_range(unsigned int max) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    unsigned int seed = ts.tv_nsec ^ (my_pid << 16);
    return (seed % max);
}

int main(int argc, char *argv[]) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s <filename> [statsfile]\n",
            argv[0]);
    return 1;
  }

  const char *filename = argv[1];
  char lockfile[512];
  snprintf(lockfile, sizeof(lockfile), "%s.lck", filename);

  if (argc >= 3) {
    stats_file = argv[2];
  }

  my_pid = getpid();

  signal(SIGINT, sigint_handler);

  while (!got_sigint) {
    if (acquire_lock(lockfile) < 0) {
      printf("Не смогли взять лок. PID: %d\n", my_pid);
      break;
    }

    success_count++;

    usleep(1000000);

    if (release_lock(lockfile, my_pid) < 0) {
      printf("Не смогли отпустить лок. PID: %d\n", my_pid);
      break;
    }

    usleep(10000);
  }

  if (got_sigint) {
    write_stats_to_file(stats_file, success_count);
  }

  return 0;
}