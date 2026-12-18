#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include "munit.h"

#include "buffer_util.h"
#include "read_socket.h"
#include "request_util.h"
#include "common.h"

void token_array_init(struct hs_token_array_s *array, int capacity) {
  array->buf =
      (struct hsh_token_s *)malloc(sizeof(struct hsh_token_s) * capacity);
  array->capacity = capacity;
}

void test_callback(struct http_request_s* request) {
  *((int*)request->data) = 1;
}

struct http_request_s* setup_test_request() {
  struct http_request_s* request = calloc(1, sizeof(struct http_request_s));
  request->server = calloc(1, sizeof(struct http_server_s));

  token_array_init(&request->tokens, 32);

  request->server->request_handler = &test_callback;

  return request;
}

void destroy_test_request(struct http_request_s* request) {
  free(request->server);
  free(request->buffer.buf);
  free(request->tokens.buf);
  free(request);
}

MunitResult test_read_socket_small_body(const MunitParameter params[], void* data) {
  (void)params;
  (void)data;

  struct http_request_s* request = setup_test_request();

  int callback_ran = 0;
  request->data = (void*)&callback_ran;

  struct hs_read_opts_s opts = {
    .max_request_buf_capacity = 4096,
    .initial_request_buf_capacity = 1024,
    .eof_rc = -1
  };

  int fd = openat(AT_FDCWD, "test/unit/read_socket.txt", O_RDONLY);
  request->socket = fd;

  hs_read_request_and_exec_user_cb(request, opts);

  munit_assert_int(request->timeout, ==, HTTP_REQUEST_TIMEOUT);
  munit_assert_int64(request->server->memused, ==, 1024);
  munit_assert(callback_ran);

  struct hsh_token_s tok = request->tokens.buf[request->tokens.size-1];

  munit_assert_memory_equal(tok.len, "Hello, World!",
                            &request->buffer.buf[tok.index]);

  close(fd);

  destroy_test_request(request);

  return MUNIT_OK;
}

MunitResult test_read_socket_small_body_expand_buffer(const MunitParameter params[], void* data) {
  (void)params;
  (void)data;

  struct http_request_s* request = setup_test_request();

  int callback_ran = 0;
  request->data = (void*)&callback_ran;

  struct hs_read_opts_s opts = {
    .max_request_buf_capacity = 4096,
    .initial_request_buf_capacity = 8,
    .eof_rc = -1
  };

  int fd = openat(AT_FDCWD, "test/unit/read_socket.txt", O_RDONLY);
  request->socket = fd;

  hs_read_request_and_exec_user_cb(request, opts);
  munit_assert_int64(request->server->memused, ==, 128);

  struct hsh_token_s tok = request->tokens.buf[request->tokens.size-1];

  munit_assert_memory_equal(tok.len, "Hello, World!",
                            &request->buffer.buf[tok.index]);

  munit_assert(callback_ran);

  close(fd);

  destroy_test_request(request);

  return MUNIT_OK;
}

void test_chunk_callback(struct http_request_s* request) {
  *((int*)request->data) = 2;
}

MunitResult test_read_socket_large_body(const MunitParameter params[], void* data) {
  (void)params;
  (void)data;

  struct http_request_s* request = setup_test_request();

  int callback_ran = 0;
  request->data = (void*)&callback_ran;

  request->chunk_cb = &test_chunk_callback;

  struct hs_read_opts_s opts = {
    .max_request_buf_capacity = 72,
    .initial_request_buf_capacity = 72,
    .eof_rc = -1
  };

  int fd = openat(AT_FDCWD, "test/unit/read_socket.txt", O_RDONLY);
  request->socket = fd;

  hs_read_request_and_exec_user_cb(request, opts);

  munit_assert(HTTP_FLAG_CHECK(request->flags, HTTP_FLG_STREAMED));
  munit_assert_int(callback_ran, ==, 1);

  hs_read_request_and_exec_user_cb(request, opts);
  munit_assert_int(callback_ran, ==, 2);

  struct hsh_token_s tok = request->tokens.buf[request->tokens.size-1];
  munit_assert_memory_equal(tok.len, "Hello, ",
                            &request->buffer.buf[tok.index]);

  hs_read_request_and_exec_user_cb(request, opts);
  tok = request->tokens.buf[request->tokens.size-1];
  munit_assert_memory_equal(tok.len, "World!",
                            &request->buffer.buf[tok.index]);

  close(fd);
  destroy_test_request(request);

  return MUNIT_OK;
}

MunitResult test_read_socket_no_body_not_streamed(const MunitParameter params[], void* data) {
  (void)params;
  (void)data;

  struct http_request_s* request = setup_test_request();
  int callback_ran = 0;
  request->data = (void*)&callback_ran;

  int fds[2];
  munit_assert_int(pipe(fds), ==, 0);
  const char* req_str = "GET / HTTP/1.1\r\nHost: localhost\r\n\r\n";
  ssize_t w = write(fds[1], req_str, strlen(req_str));
  munit_assert_size(w, ==, strlen(req_str));
  close(fds[1]);

  struct hs_read_opts_s opts = {
    .max_request_buf_capacity = 4096,
    .initial_request_buf_capacity = 1024,
    .eof_rc = -1
  };
  request->socket = fds[0];

  enum hs_read_rc_e rc = hs_read_request_and_exec_user_cb(request, opts);
  munit_assert_int(rc, ==, HS_READ_RC_SUCCESS);
  munit_assert_int(callback_ran, ==, 1);
  munit_assert_false(HTTP_FLAG_CHECK(request->flags, HTTP_FLG_STREAMED));

  close(fds[0]);
  destroy_test_request(request);
  return MUNIT_OK;
}

MunitResult test_read_socket_keep_alive_resets_tokens(const MunitParameter params[], void* data) {
  (void)params;
  (void)data;

  struct http_request_s* request = setup_test_request();
  request->flags = HTTP_AUTOMATIC;
  int callback_ran = 0;
  request->data = (void*)&callback_ran;

  struct hs_read_opts_s opts = {
    .max_request_buf_capacity = 4096,
    .initial_request_buf_capacity = 1024,
    .eof_rc = -1
  };

  int fds1[2];
  munit_assert_int(pipe(fds1), ==, 0);
  const char* req1 = "GET /first HTTP/1.1\r\nHost: example\r\n\r\n";
  ssize_t w1 = write(fds1[1], req1, strlen(req1));
  munit_assert_size(w1, ==, strlen(req1));
  close(fds1[1]);
  request->socket = fds1[0];

  enum hs_read_rc_e rc = hs_read_request_and_exec_user_cb(request, opts);
  munit_assert_int(rc, ==, HS_READ_RC_SUCCESS);
  munit_assert_int(callback_ran, ==, 1);
  close(fds1[0]);

  _hs_buffer_free(&request->buffer, &request->server->memused);
  callback_ran = 0;

  int fds2[2];
  munit_assert_int(pipe(fds2), ==, 0);
  const char* req2 = "POST /second HTTP/1.1\r\nContent-Length: 2\r\n\r\nok";
  ssize_t w2 = write(fds2[1], req2, strlen(req2));
  munit_assert_size(w2, ==, strlen(req2));
  close(fds2[1]);
  request->socket = fds2[0];

  rc = hs_read_request_and_exec_user_cb(request, opts);
  munit_assert_int(rc, ==, HS_READ_RC_SUCCESS);
  munit_assert_int(callback_ran, ==, 1);

  http_string_t method = hs_get_token_string(request, HSH_TOK_METHOD);
  munit_assert_int(method.len, ==, 4);
  munit_assert_memory_equal(4, "POST", method.buf);

  http_string_t target = hs_get_token_string(request, HSH_TOK_TARGET);
  munit_assert_int(target.len, ==, 7);
  munit_assert_memory_equal(7, "/second", target.buf);

  http_string_t body = hs_get_token_string(request, HSH_TOK_BODY);
  munit_assert_int(body.len, ==, 2);
  munit_assert_memory_equal(2, "ok", body.buf);

  close(fds2[0]);
  destroy_test_request(request);
  return MUNIT_OK;
}
