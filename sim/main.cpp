// Host driver for the simulated firmware.
//   sulphon-sim test [part]     runs the test suite (or the tests whose name contains part), exit code 1 on a failed check
//   sulphon-sim shots <dir>     writes one PNG per page and per clock face
#include <unistd.h>
#include <sys/wait.h>
#include "../Sulphon/Sulphon.ino"

static int checks = 0, failed = 0; static const char* curTest = "";
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("  FAIL %s:%d [%s] %s\n", __FILE__, __LINE__, curTest, #c); } } while (0)
#define CHECK_EQ(a, b) do { checks++; long long _a = (long long)(a), _b = (long long)(b); if (_a != _b) { failed++; \
  printf("  FAIL %s:%d [%s] %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, curTest, #a, #b, _a, _b); } } while (0)

static const time_t T0 = 1797000000;                       // Fri 2026-12-11 20:00:00 UTC
// Runs the main loop for ms of virtual time.
// Runs the main loop for ms of virtual time. Short spans use 4 ms steps (gesture timing); the middle of a span
// longer than 3 s uses 200 ms steps.
static void run(int ms) {
  int64_t end = sim::monoUs + (int64_t)ms * 1000;
  while (sim::monoUs < end) {
    bool coarse = ms > 3000 && end - sim::monoUs > 1000000 && sim::monoUs - (end - (int64_t)ms * 1000) > 1000000;
    sim::advance(coarse ? 200000 : 4000); loop();
  }
}
static void boot() {
  sim::reset(); sim::panel.init(NW, NH, TFT_DC, TFT_CS); sim::setWallClock(T0);
  setenv("TZ", "UTC0", 1); tzset();
  R.magic = 0;                                             // cold boot: runtime state starts from defaults
  setup();
  strcpy(S.tz, "UTC0"); applyTZ(); S.timeoutIdx = 4; S.clicks = false; R.timeSynced = true;
  run(200);
}
static void press() {
#if HAS_TOUCHSCREEN
  sim::touch(160, 120);
#else
  sim::setPin(PIN_TOUCH, 1);
#endif
}
static void unpress() {
#if HAS_TOUCHSCREEN
  sim::release();
#else
  sim::setPin(PIN_TOUCH, 0);
#endif
}
static void tap(int n = 1) { for (int i = 0; i < n; i++) { press(); run(70); unpress(); run(90); } run(TAP_GAP_MS + 120); }
static void hold(int ms) { press(); run(ms); unpress(); run(120); }
static void console(const char* line) { sim::serialOut.clear(); sim::serialIn += line; sim::serialIn += "\n"; run(40); }
// One HTTP request against the panel server. Returns the raw response.
static std::string http(const std::string& target, bool header = true, const char* method = "GET") {
  sim::httpOut.clear();
  sim::httpIn.push_back(std::string(method) + " " + target + " HTTP/1.1\r\nHost: sulphon.local\r\n" + (header ? "X-Sulphon: 1\r\n" : "") + "\r\n");
  for (int i = 0; i < 3; i++) server.handleClient();
  return sim::httpOut;
}
static bool has(const std::string& s, const char* needle) { return s.find(needle) != std::string::npos; }
static void shot(const char* dir, const char* name) {
  char fn[300]; snprintf(fn, sizeof fn, "%s/%s.png", dir, name);
  sim::writePng(fn, sim::panel.px.data(), sim::panel.w, sim::panel.h, NW > 160 ? 1 : 2);
}
#include "tests.h"

static int shots(const char* out) {
  boot();
  static const char* PN[P_COUNT] = {"clock", "weather", "sky", "focus", "timer", "stopwatch", "alarms", "world", "calendar", "breathe", "game",
                                    "power", "system", "settings", "about", "radar"};
  for (int p = 0; p < P_COUNT; p++) {
    page = p; transDir = 0; run(700);
    char n[40]; snprintf(n, sizeof n, "page_%02d_%s", p, PN[p]); shot(out, n);
  }
  page = P_CLOCK;
  for (int f = 0; f < FACE_N; f++) {
    S.face = f; run(1000);
    char n[40]; snprintf(n, sizeof n, "face_%02d_%s", f, FACE_TXT[f]); for (char* c = n; *c; c++) *c = tolower(*c); shot(out, n);
  }
  return 0;
}
int main(int argc, char** argv) {
  if (argc >= 3 && !strcmp(argv[1], "shots")) return shots(argv[2]);
  if (argc >= 2 && !strcmp(argv[1], "test")) {
    // Every test runs in its own child process: the sketch keeps its state in globals and function statics,
    // and a test must not inherit them from the one before.
    int ran = 0;
    for (auto& t : TESTS) {
      if (argc >= 3 && !strstr(t.name, argv[2])) continue;           // optional filter: part of a test name
      fflush(stdout);
      int fd[2]; if (pipe(fd)) return 2;
      pid_t pid = fork();
      if (pid == 0) {
        close(fd[0]); checks = failed = 0; curTest = t.name; t.fn();
        int r[2] = {checks, failed}; if (write(fd[1], r, sizeof r) != (ssize_t)sizeof r) exit(3);
        fflush(stdout); exit(0);                                      // exit(), not _exit(): coverage counters are written
      }
      close(fd[1]); int r[2] = {0, 1}; bool got = read(fd[0], r, sizeof r) == (ssize_t)sizeof r; close(fd[0]);
      int st = 0; waitpid(pid, &st, 0);
      if (!got || !WIFEXITED(st) || WEXITSTATUS(st)) { r[1] = r[1] ? r[1] : 1; printf("  FAIL [%s] the test process ended abnormally\n", t.name); }
      checks += r[0]; failed += r[1]; ran++;
      printf("%s %s\n", r[1] ? "FAIL" : "ok  ", t.name);
    }
    printf("%d tests, %d checks, %d failed (%s, %dx%d)\n", ran, checks, failed, BOARD_NAME, NW, NH);
    return failed || !ran ? 1 : 0;
  }
  fprintf(stderr, "usage: %s test | shots <dir>\n", argv[0]);
  return 2;
}
