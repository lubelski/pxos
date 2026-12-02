/* Calls the PxOS desktop library from C, as a front end would: the store,
 * categories, memos and pairs, the status, the generation, and the
 * listener for one whole session with a device played by this program.
 * Run by check.sh; exits non-zero on the first thing that is wrong. */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "pxos_desktop.h"

static int failures = 0;
#define CHECK(c)                                                    \
  do {                                                              \
    if (!(c)) {                                                     \
      fprintf(stderr, "check.c:%d: failed: %s (%s)\n", __LINE__, #c, \
              pxos_last_error());                                   \
      failures++;                                                   \
    }                                                               \
  } while (0)

static int contains(char* json, const char* needle) {
  int yes = json && strstr(json, needle) != NULL;
  if (!yes) fprintf(stderr, "  no %s in %s\n", needle, json ? json : "(null)");
  pxos_string_free(json);
  return yes;
}

/* --- The listener, on a thread of its own --- */
static int events_done = 0, events_hello = 0;
static void on_event(void* context, const char* json) {
  (void)context;
  printf("  event %s\n", json);
  if (strstr(json, "\"event\":\"done\"")) events_done++;
  if (strstr(json, "\"event\":\"hello\"")) events_hello++;
}
static void* run(void* l) {
  pxos_listener_run((PxosListener*)l, 1, on_event, NULL);
  return NULL;
}

/* --- A device, as little as plays one session --- */
static int fd;
static char buf[8192];
static size_t have = 0;
static int read_line(char* out, size_t max) {
  for (;;) {
    char* nl = memchr(buf, '\n', have);
    if (nl) {
      size_t n = (size_t)(nl - buf);
      if (n >= max) return 0;
      memcpy(out, buf, n);
      out[n] = 0;
      memmove(buf, nl + 1, have - n - 1);
      have -= n + 1;
      return 1;
    }
    ssize_t got = recv(fd, buf + have, sizeof(buf) - have, 0);
    if (got <= 0) return 0;
    have += (size_t)got;
  }
}
static void skip(size_t n) { /* n bytes and a line feed */
  char line[8192];
  while (have < n + 1) {
    ssize_t got = recv(fd, buf + have, sizeof(buf) - have, 0);
    if (got <= 0) return;
    have += (size_t)got;
  }
  memcpy(line, buf, n);
  memmove(buf, buf + n + 1, have - n - 1);
  have -= n + 1;
}
static void say(const char* s) { send(fd, s, strlen(s), 0); }

int main(int argc, char** argv) {
  if (argc != 2) {
    fprintf(stderr, "usage: check DIR\n");
    return 2;
  }
  printf("library %s, sync version %u\n", pxos_library_version(), pxos_sync_version());
  CHECK(pxos_sync_version() == 2);

  PxosStore* s = pxos_store_open(argv[1]);
  CHECK(s != NULL);
  if (!s) return 1;
  uint64_t g0 = pxos_generation(s);
  char id[9];
  CHECK(pxos_memo_add(s, "Shopping\nMilk \"and\" eggs", id) == PXOS_OK);
  CHECK(strlen(id) == 8);
  CHECK(pxos_memo_edit(s, id, "Shopping\nMilk, eggs") == PXOS_OK);
  CHECK(pxos_category_add(s, "Errands") == PXOS_OK);
  CHECK(pxos_category_add(s, "errands") == PXOS_REFUSED);
  CHECK(pxos_memo_file(s, id, "Errands") == PXOS_OK);
  CHECK(pxos_memo_file(s, id, "Nowhere") == PXOS_NOT_FOUND);
  CHECK(pxos_memo_edit(s, "0000abcd", "x") == PXOS_NOT_FOUND);
  CHECK(pxos_memo_edit(s, "not an id", "x") == PXOS_ERROR);
  CHECK(contains(pxos_memos_json(s), "\"category\":\"Errands\",\"text\":\"Shopping\\nMilk, eggs\""));
  CHECK(contains(pxos_categories_json(s), "{\"name\":\"Errands\",\"on_device\":false}"));
  CHECK(contains(pxos_pairs_json(s), "[]"));
  CHECK(pxos_pair_keep(s, id) == PXOS_NOT_FOUND);
  CHECK(pxos_generation(s) > g0);

  /* One session: the listener on a thread, this program the device. */
  PxosListener* l = pxos_listener_open(argv[1], 0, 0);
  CHECK(l != NULL);
  if (!l) return 1;
  uint16_t port = pxos_listener_port(l);
  pthread_t t;
  pthread_create(&t, NULL, run, l);
  fd = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in a;
  memset(&a, 0, sizeof(a));
  a.sin_family = AF_INET;
  a.sin_port = htons(port);
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  CHECK(connect(fd, (struct sockaddr*)&a, sizeof(a)) == 0);
  char line[512];
  say("pxos-sync 2 hello store=5eed0001 app=memos firmware=c-check\n");
  CHECK(read_line(line, sizeof(line)) && strncmp(line, "pxos-sync 2 desktop=", 20) == 0);
  say("changes since=0 top=0 count=0\ncategories count=0\nend\n");
  CHECK(read_line(line, sizeof(line)) && strncmp(line, "writes count=", 13) == 0);
  int count = atoi(line + 13);
  char results[4096] = "";
  for (int i = 0; i < count; i++) {
    CHECK(read_line(line, sizeof(line)));
    if (strncmp(line, "category add", 12) == 0) {
      strcat(results, "category applied number=3\n");
    } else if (strncmp(line, "write bytes=", 12) == 0) {
      skip((size_t)atoi(line + 12));
      strcat(results, "applied id=");
      strcat(results, id);
      strcat(results, " rev=1\n");
    }
  }
  CHECK(count == 2);
  CHECK(read_line(line, sizeof(line)) && strcmp(line, "end") == 0);
  char head[64];
  snprintf(head, sizeof(head), "results count=%d through=2\n", count);
  say(head);
  say(results);
  say("end\n");
  CHECK(read_line(line, sizeof(line)) && strcmp(line, "ack through=2") == 0);
  close(fd);
  pthread_join(t, NULL);
  pxos_listener_free(l);
  CHECK(events_hello == 1 && events_done == 1);

  /* What the device said, and nothing waiting for it now. */
  CHECK(contains(pxos_status_json(s), "\"store\":\"5eed0001\",\"sync\":2,\"firmware\":\"c-check\""));
  CHECK(contains(pxos_status_json(s), "\"since\":2,\"pending\":0"));
  CHECK(contains(pxos_categories_json(s), "{\"name\":\"Errands\",\"on_device\":true}"));
  CHECK(pxos_memo_delete(s, id) == PXOS_OK);
  CHECK(contains(pxos_status_json(s), "\"pending\":1"));
  pxos_store_close(s);
  printf("%s\n", failures ? "FAILED" : "c check passed");
  return failures ? 1 : 0;
}
