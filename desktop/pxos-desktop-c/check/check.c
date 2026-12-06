/* Calls the PxOS desktop library from C, as a front end would: the store,
 * categories, memos and pairs, the status, the generation, and the
 * listener with a device played by this program: one that is not paired,
 * and one that asks to pair and is cancelled from here, as a person would
 * from a front end. A whole sealed session needs the cryptography, which
 * the Rust tests and the shared suite run (docs/sync.md).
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
static volatile int events_refused = 0, events_requested = 0, events_cancelled = 0;
static void on_event(void* context, const char* json) {
  (void)context;
  printf("  event %s\n", json);
  if (strstr(json, "\"event\":\"refused\"") && strstr(json, "\"reason\":\"not_paired\"")) events_refused++;
  if (strstr(json, "\"event\":\"pair_requested\"") && strstr(json, "\"replaces\":false")) events_requested++;
  if (strstr(json, "\"event\":\"pair_ended\",\"paired\":false,\"reason\":\"cancelled\"")) events_cancelled++;
}
static void* run(void* l) {
  pxos_listener_run((PxosListener*)l, 2, on_event, NULL);
  return NULL;
}

/* --- A device, as little as says hello --- */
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
static int connect_to(uint16_t port) {
  have = 0;
  fd = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in a;
  memset(&a, 0, sizeof(a));
  a.sin_family = AF_INET;
  a.sin_port = htons(port);
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  return connect(fd, (struct sockaddr*)&a, sizeof(a)) == 0;
}
static void say(const char* s) { send(fd, s, strlen(s), 0); }

int main(int argc, char** argv) {
  if (argc != 2) {
    fprintf(stderr, "usage: check DIR\n");
    return 2;
  }
  printf("library %s, sync version %u\n", pxos_library_version(), pxos_sync_version());
  CHECK(pxos_sync_version() == 5);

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

  /* The listener on a thread, this program the device. */
  PxosListener* l = pxos_listener_open(argv[1], 0, 0);
  CHECK(l != NULL);
  if (!l) return 1;
  uint16_t port = pxos_listener_port(l);
  CHECK(pxos_listener_pair_code(l, "123456") == PXOS_ERROR); /* nobody waiting */
  pthread_t t;
  pthread_create(&t, NULL, run, l);
  char line[512];
  /* Not paired: turned away at the hello, before anything else. */
  CHECK(connect_to(port));
  say("pxos-sync 5 hello store=5eed0001 app=memos firmware=c-check pair=0123456789abcdef\n");
  CHECK(read_line(line, sizeof(line)) && strcmp(line, "error reason=not_paired") == 0);
  close(fd);
  /* Asks to pair; the front end (here) cancels. */
  CHECK(connect_to(port));
  say("pxos-sync 5 hello store=5eed0001 app=memos firmware=c-check pair=new\npake bytes=4\nxxxx\n");
  for (int i = 0; i < 500 && !events_requested; i++) usleep(10000);
  CHECK(events_requested == 1);
  CHECK(pxos_listener_pair_code(l, "12345") == PXOS_ERROR); /* not six digits */
  pxos_listener_pair_cancel(l);
  CHECK(read_line(line, sizeof(line)) && strcmp(line, "error reason=cancelled") == 0);
  close(fd);
  pthread_join(t, NULL);
  pxos_listener_free(l);
  CHECK(events_refused == 1 && events_cancelled == 1);

  CHECK(contains(pxos_status_json(s), "\"paired\":null"));
  CHECK(contains(pxos_backups_json(s), "[]")); /* none kept yet */
  CHECK(pxos_restore_request(s, "5eed0001", "2026-12-05-183000Z") == PXOS_NOT_FOUND); /* no such backup */
  CHECK(pxos_restore_cancel(s) == PXOS_OK);
  CHECK(contains(pxos_status_json(s), "\"restore\":null"));
  CHECK(pxos_forget_device(s) == PXOS_OK);
  CHECK(pxos_memo_delete(s, id) == PXOS_OK);
  pxos_store_close(s);
  printf("%s\n", failures ? "FAILED" : "c check passed");
  return failures ? 1 : 0;
}
