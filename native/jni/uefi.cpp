// Samsung One UI support for Andycar/isodrive. GPL-3.0
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static const char script[] =
#include "session.inc"
;

static const char ready[] = "/data/adb/isodrive-session/ready";
// Only the kernel that created a session can own its saved USB bindings.
static bool currentSession() {
  if (access(ready, F_OK) != 0) return false;
  char saved[64], current[64];
  FILE *fp = fopen("/data/adb/isodrive-session/boot", "r");
  if (!fp) return true;  // Keep the recovery path available on I/O errors.
  bool ok = fgets(saved, sizeof(saved), fp);
  fclose(fp);
  fp = fopen("/proc/sys/kernel/random/boot_id", "r");
  if (!fp) return true;
  ok = ok && fgets(current, sizeof(current), fp);
  fclose(fp);
  return !ok || !strcmp(saved, current);
}

static const char lockPath[] = "/data/adb/isodrive.lock";
static const char port[] = "/sys/class/typec/port0";
static const char partner[] = "/sys/class/typec/port0-partner";

static int runScript(const char *action, const char *path) {
  // Only constant program text is parsed by sh. The image is a positional argument.
  char *env[] = {const_cast<char *>("PATH=/system/bin"), nullptr};
  execle("/system/bin/sh", "sh", "-c", script, "isodrive", action, path,
         static_cast<char *>(nullptr), env);
  perror("Starting Android shell");
  return 1;
}

static int sessionLock(int flags) {
  int fd = open(lockPath, O_RDWR | O_CREAT | O_NOFOLLOW, 0600);
  if (fd < 0) return -1;
  if (flock(fd, LOCK_EX | flags) == 0) return fd;
  close(fd);
  return -1;
}

// The gadget disconnects during normal USB resets. Track the physical Type-C
// partner instead. An unreadable or missing controller is an unknown state.
static int cable() {
  struct stat st;
  if (lstat(partner, &st) == 0) return 1;
  if (errno != ENOENT || stat(port, &st) != 0) return -1;
  return 0;
}

static bool sameSession(int fd) {
  struct stat before, now;
  return fstat(fd, &before) == 0 && lstat(ready, &now) == 0 &&
         before.st_dev == now.st_dev && before.st_ino == now.st_ino;
}

static int watch(int marker, bool armed) {
  int absent = 0;
  while (sameSession(marker)) {
    int state = cable();
    if (state == 1) armed = true;
    if (armed && state == 0) {
      // Four half-second intervals with no partner filter transient changes.
      if (++absent >= 5) {
        int lock = sessionLock(0);
        if (lock < 0) return 1;
        if (!sameSession(marker)) return 0;
        if (cable() == 0) return runScript("restore", "");
        close(lock);
        absent = 0;
      }
    } else {
      absent = 0;
    }
    usleep(500000);
  }
  return 0;
}

static int mountAndWatch(int lock, const char *path) {
  int initial = cable();
  if (initial < 0) {
    fputs("Cannot monitor the USB-C port. No changes made.\n", stderr);
    return 1;
  }
  pid_t setup = fork();
  if (setup < 0) { perror("Starting mount"); return 1; }
  if (setup == 0) _exit(runScript("uefi", path));
  // A cable may be inserted and removed while Android reconfigures USB.
  bool armed = initial == 1;
  int status;
  for (;;) {
    pid_t result = waitpid(setup, &status, WNOHANG);
    if (result == setup) break;
    if (result < 0 && errno != EINTR) { perror("Waiting for mount"); return 1; }
    if (!armed && cable() == 1) armed = true;
    usleep(100000);
  }
  if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) return 1;

  // Keep the original marker open so a later session cannot reuse its inode.
  // Its advisory lock also lets --status report whether the monitor is alive.
  int marker = open(ready, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
  int nullfd = open("/dev/null", O_RDWR);
  if (marker >= 0 && nullfd >= 0 && flock(marker, LOCK_EX | LOCK_NB) == 0) {
    pid_t pid = fork();
    if (pid == 0) {
      close(lock);
      signal(SIGHUP, SIG_IGN);
      setsid();
      chdir("/");
      for (int i = 0; i <= 2; ++i) dup2(nullfd, i);
      if (nullfd > 2) close(nullfd);
      _exit(watch(marker, armed));
    }
    if (pid > 0) {
      puts("Automatic USB restore enabled. Leave unplugged for at least 3 seconds.");
      return 0;
    }
  }
  perror("Starting unplug monitor");
  fputs("Restoring USB after monitor startup failure.\n", stderr);
  pid_t rollback = fork();
  if (rollback == 0) _exit(runScript("restore", ""));
  if (rollback > 0) while (waitpid(rollback, nullptr, 0) < 0 && errno == EINTR) {}
  return 1;
}

int isodrive_legacy_main(int argc, char **argv);

int main(int argc, char **argv) {
  const char *arg = argc > 1 ? argv[1] : "";
  if (!strcmp(arg, "--help")) {
    puts("isodrive --uefi /absolute/image.iso   Read-only USB disk with restore on unplug\n"
         "isodrive --status | --restore\n"
         "isodrive FILE [-rw|-cdrom] [-configfs|-usbgadget]   Traditional mode\n"
         "isodrive   Unmount or restore the active UEFI session");
    return 0;
  }
  if (getuid() != 0) {
    fputs("Run as root.\n", stderr);
    return 1;
  }
  if ((!strcmp(arg, "--status") || !strcmp(arg, "--session")) && argc == 2) {
    int marker = currentSession() ? open(ready, O_RDONLY | O_NOFOLLOW | O_CLOEXEC) : -1;
    if (marker >= 0) {
      bool running = flock(marker, LOCK_SH | LOCK_NB) < 0 && errno == EWOULDBLOCK;
      printf("session=%s\n", running ? "watching" : "manual");
      close(marker);
    } else {
      puts("session=idle");
    }
    if (!strcmp(arg, "--session")) return 0;
    fflush(stdout);
    return runScript("status", "");
  }
  int lock = sessionLock(LOCK_NB);
  if (lock < 0) { perror("Locking USB session"); return 1; }
  bool active = currentSession();
  if ((argc == 1 && active) || (argc == 2 && !strcmp(arg, "--restore")))
    return runScript("restore", "");
  if (!strcmp(arg, "--uefi") && argc == 3 && argv[2][0] == '/' && !strchr(argv[2], '\n'))
    return mountAndWatch(lock, argv[2]);
  if (active || !strncmp(arg, "--", 2)) {
    fputs("Check isodrive --help or restore the current UEFI session first.\n", stderr);
    return 2;
  }
  return isodrive_legacy_main(argc, argv);
}
