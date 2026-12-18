#include <errno.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include "munit.h"

#include "test_write_socket.h"
#include "write_socket.h"
#include "common.h"

static int write_stub_enabled = 0;

enum hs_test_write_mode_e hs_test_write_mode;
char* captured_write_buf = NULL;
size_t captured_write_size = 0;

void hs_test_enable_write_stub(int enabled) {
  write_stub_enabled = enabled;
}

void hs_test_reset_capture(void) {
  free(captured_write_buf);
  captured_write_buf = NULL;
  captured_write_size = 0;
}

ssize_t hs_test_write(int fd, char const *data, size_t size) {
  if (write_stub_enabled) {
    switch (hs_test_write_mode) {
      case HS_TEST_WRITE_SUCCESS:
        return size;
      case HS_TEST_WRITE_PARTIAL:
        return size / 2;
      case HS_TEST_WRITE_CAPTURE:
        captured_write_buf = realloc(captured_write_buf, captured_write_size + size);
        memcpy(captured_write_buf + captured_write_size, data, size);
        captured_write_size += size;
        return size;
      case HS_TEST_WRITE_EAGAIN:
        errno = EAGAIN;
        return -1;
      case HS_TEST_WRITE_ECONNRESET:
        errno = ECONNRESET;
        return -1;
    }
    return 0;
  } else {
    return write(fd, data, size);
  }
}

static struct http_request_s* setup_test_request() {
  struct http_request_s* request = calloc(1, sizeof(struct http_request_s));
  request->server = calloc(1, sizeof(struct http_server_s));

  request->buffer.buf = (char *)calloc(1, 1024);
  request->buffer.capacity = 1024;

  return request;
}

static void destroy_test_request(struct http_request_s* request) {
  free(request->server);
  free(request->buffer.buf);
  free(request->tokens.buf);
  free(request);
}

MunitResult test_write_socket_partial(const MunitParameter params[], void* data) {
  (void)params;
  (void)data;

  struct http_request_s* request = setup_test_request();

  request->buffer.length = 512;

  hs_test_write_mode = HS_TEST_WRITE_PARTIAL;
  hs_test_enable_write_stub(1);
  enum hs_write_rc_e rc = hs_write_socket(request);

  munit_assert_int(rc, ==, HS_WRITE_RC_CONTINUE);

  hs_test_enable_write_stub(0);
  destroy_test_request(request);

  return MUNIT_OK;
}

MunitResult test_write_socket_stale_errno(const MunitParameter params[], void* data) {
  (void)params;
  (void)data;

  struct http_request_s* request = setup_test_request();
  request->buffer.length = 512;

  hs_test_write_mode = HS_TEST_WRITE_SUCCESS;
  hs_test_enable_write_stub(1);
  errno = EPIPE;
  enum hs_write_rc_e rc = hs_write_socket(request);
  errno = 0;

  munit_assert_int(rc, ==, HS_WRITE_RC_SUCCESS_CLOSE);

  hs_test_enable_write_stub(0);
  destroy_test_request(request);

  return MUNIT_OK;
}

MunitResult test_write_socket_error_codes(const MunitParameter params[], void* data) {
  (void)params;
  (void)data;

  struct http_request_s* request = setup_test_request();
  request->buffer.length = 512;

  hs_test_enable_write_stub(1);

  hs_test_write_mode = HS_TEST_WRITE_EAGAIN;
  munit_assert_int(hs_write_socket(request), ==, HS_WRITE_RC_CONTINUE);

  hs_test_write_mode = HS_TEST_WRITE_ECONNRESET;
  munit_assert_int(hs_write_socket(request), ==, HS_WRITE_RC_SOCKET_ERR);

  errno = 0;
  hs_test_enable_write_stub(0);
  destroy_test_request(request);

  return MUNIT_OK;
}
