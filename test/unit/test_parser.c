#include "munit.h"
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "parser.h"

void setup_buffer_and_parser(struct hsh_parser_s *parser,
                             struct hsh_buffer_s *buffer, char const *req_str) {
  // setup parser
  hsh_parser_init(parser);

  // setup input buffer
  int len = strlen(req_str);
  buffer->buf = malloc(1024);
  buffer->capacity = 1024;
  memcpy(buffer->buf, req_str, len);
  buffer->length = len;
  buffer->sequence_id = 1;
}

MunitResult test_parser_small_body_complete(const MunitParameter params[],
                                            void *data) {
  (void)params;
  (void)data;
  char const *request_string =
      "GET /foo HTTP/1.1\r\nHost: www.jeremycw.com\r\nContent-Length: "
      "16\r\n\r\naaaaaaaaaaaaaaaa";

  struct hsh_parser_s parser = {0};
  struct hsh_buffer_s buffer = {0};
  setup_buffer_and_parser(&parser, &buffer, request_string);

  enum hsh_token_e expected_types[] = {
      HSH_TOK_METHOD,       HSH_TOK_TARGET,       HSH_TOK_VERSION,
      HSH_TOK_HEADER_KEY,   HSH_TOK_HEADER_VALUE, HSH_TOK_HEADER_KEY,
      HSH_TOK_HEADER_VALUE, HSH_TOK_HEADERS_DONE, HSH_TOK_BODY};

  char const *expected_values[] = {"GET",
                                   "/foo",
                                   "HTTP/1.1",
                                   "Host",
                                   "www.jeremycw.com",
                                   "Content-Length",
                                   "16",
                                   "",
                                   "aaaaaaaaaaaaaaaa"};

  int i = 0;
  struct hsh_token_s out;
  while ((out = hsh_parser_exec(&parser, &buffer, 1024)).type != HSH_TOK_NONE) {
    munit_assert_memory_equal(out.len, expected_values[i],
                              &buffer.buf[out.index]);
    munit_assert(expected_types[i] == out.type);
    if (out.type == HSH_TOK_HEADERS_DONE) {
      munit_assert(out.flags == 0);
    }
    i++;
  }

  munit_assert(i == 9);

  free(buffer.buf);

  return MUNIT_OK;
}

MunitResult test_parser_small_body_partial(const MunitParameter params[],
                                           void *data) {
  (void)params;
  (void)data;
  char const *request_string =
      "GET /foo HTTP/1.1\r\nHost: www.jeremycw.com\r\nContent-Length: "
      "16\r\n\r\naaaaaaaa";

  struct hsh_parser_s parser = {0};
  struct hsh_buffer_s buffer = {0};
  setup_buffer_and_parser(&parser, &buffer, request_string);

  enum hsh_token_e expected_types[] = {
      HSH_TOK_METHOD,       HSH_TOK_TARGET,       HSH_TOK_VERSION,
      HSH_TOK_HEADER_KEY,   HSH_TOK_HEADER_VALUE, HSH_TOK_HEADER_KEY,
      HSH_TOK_HEADER_VALUE, HSH_TOK_HEADERS_DONE};

  char const *expected_values[] = {
      "GET", "/foo", "HTTP/1.1", "Host", "www.jeremycw.com", "Content-Length",
      "16",  ""};

  int i = 0;
  struct hsh_token_s out;
  while ((out = hsh_parser_exec(&parser, &buffer, 1024)).type != HSH_TOK_NONE) {
    munit_assert_memory_equal(out.len, expected_values[i],
                              &buffer.buf[out.index]);
    munit_assert(expected_types[i] == out.type);
    i++;
  }

  munit_assert(i == 8);

  memcpy(buffer.buf + buffer.length, "aaaaaaaa", 8);
  buffer.length += 8;
  buffer.sequence_id++;

  out = hsh_parser_exec(&parser, &buffer, 1024);

  munit_assert(out.type == HSH_TOK_BODY);
  munit_assert_memory_equal(out.len, "aaaaaaaaaaaaaaaa",
                            &buffer.buf[out.index]);

  free(buffer.buf);

  return MUNIT_OK;
}

MunitResult test_parser_large_body(const MunitParameter params[], void *data) {
  (void)params;
  (void)data;
  char const *request_string =
      "GET /foo HTTP/1.1\r\nHost: www.jeremycw.com\r\nContent-Length: "
      "16\r\n\r\naaaaaaaa";

  struct hsh_parser_s parser = {0};
  struct hsh_buffer_s buffer = {0};
  setup_buffer_and_parser(&parser, &buffer, request_string);

  enum hsh_token_e expected_types[] = {
      HSH_TOK_METHOD,       HSH_TOK_TARGET,       HSH_TOK_VERSION,
      HSH_TOK_HEADER_KEY,   HSH_TOK_HEADER_VALUE, HSH_TOK_HEADER_KEY,
      HSH_TOK_HEADER_VALUE, HSH_TOK_HEADERS_DONE, HSH_TOK_BODY};

  char const *expected_values[] = {
      "GET", "/foo", "HTTP/1.1", "Host", "www.jeremycw.com", "Content-Length",
      "16",  "",     "aaaaaaaa"};

  int i = 0;
  struct hsh_token_s out;
  int max_buf_capacity = strlen(request_string);

  while ((out = hsh_parser_exec(&parser, &buffer, max_buf_capacity)).type !=
         HSH_TOK_NONE) {
    munit_assert_memory_equal(out.len, expected_values[i],
                              &buffer.buf[out.index]);
    munit_assert(expected_types[i] == out.type);
    i++;
  }

  munit_assert(i == 9);

  memcpy(buffer.buf + buffer.length, "bbbbbbbb", 8);
  buffer.length += 8;
  buffer.sequence_id++;

  out = hsh_parser_exec(&parser, &buffer, max_buf_capacity);

  munit_assert(out.type == HSH_TOK_BODY);
  munit_assert_memory_equal(out.len, "bbbbbbbb", &buffer.buf[out.index]);

  free(buffer.buf);

  return MUNIT_OK;
}

MunitResult test_parser_chunked_body(const MunitParameter params[],
                                     void *data) {
  (void)params;
  (void)data;
  char const *request_string =
      "POST /chunked/test HTTP/1.0\r\nHost: "
      "www.jeremycw.com\r\nTransfer-Encoding: "
      "chunked\r\n\r\n5\r\nabcde\r\na\r\n1234567890\r\n0\r\n\r\n";

  struct hsh_parser_s parser = {0};
  struct hsh_buffer_s buffer = {0};
  setup_buffer_and_parser(&parser, &buffer, request_string);

  enum hsh_token_e expected_types[] = {
      HSH_TOK_METHOD,       HSH_TOK_TARGET,       HSH_TOK_VERSION,
      HSH_TOK_HEADER_KEY,   HSH_TOK_HEADER_VALUE, HSH_TOK_HEADER_KEY,
      HSH_TOK_HEADER_VALUE, HSH_TOK_HEADERS_DONE, HSH_TOK_BODY,
      HSH_TOK_BODY,         HSH_TOK_BODY};

  char const *expected_values[] = {"POST",
                                   "/chunked/test",
                                   "HTTP/1.0",
                                   "Host",
                                   "www.jeremycw.com",
                                   "Transfer-Encoding",
                                   "chunked",
                                   "",
                                   "abcde",
                                   "1234567890",
                                   ""};

  int i = 0;
  struct hsh_token_s out;
  int max_buf_capacity = strlen(request_string);
  while ((out = hsh_parser_exec(&parser, &buffer, max_buf_capacity)).type !=
         HSH_TOK_NONE) {
    munit_assert_memory_equal(out.len, expected_values[i],
                              &buffer.buf[out.index]);
    munit_assert(expected_types[i] == out.type);
    i++;
  }

  munit_assert(i == 11);

  free(buffer.buf);

  return MUNIT_OK;
}

MunitResult test_parser_chunked_body_partial(const MunitParameter params[],
                                             void *data) {
  (void)params;
  (void)data;
  char const *request_string = "POST /chunked/test HTTP/1.0\r\nHost: "
                               "www.jeremycw.com\r\nTransfer-Encoding: "
                               "chunked\r\n\r\n5\r\nabcde\r\na\r\n12345678";

  struct hsh_parser_s parser = {0};
  struct hsh_buffer_s buffer = {0};
  setup_buffer_and_parser(&parser, &buffer, request_string);

  enum hsh_token_e expected_types[] = {
      HSH_TOK_METHOD,       HSH_TOK_TARGET,       HSH_TOK_VERSION,
      HSH_TOK_HEADER_KEY,   HSH_TOK_HEADER_VALUE, HSH_TOK_HEADER_KEY,
      HSH_TOK_HEADER_VALUE, HSH_TOK_HEADERS_DONE, HSH_TOK_BODY};

  char const *expected_values[] = {"POST",
                                   "/chunked/test",
                                   "HTTP/1.0",
                                   "Host",
                                   "www.jeremycw.com",
                                   "Transfer-Encoding",
                                   "chunked",
                                   "",
                                   "abcde"};

  int i = 0;
  struct hsh_token_s out;
  int max_buf_capacity = strlen(request_string);
  while ((out = hsh_parser_exec(&parser, &buffer, max_buf_capacity)).type !=
         HSH_TOK_NONE) {
    munit_assert_memory_equal(out.len, expected_values[i],
                              &buffer.buf[out.index]);
    munit_assert(expected_types[i] == out.type);
    i++;
  }

  munit_assert(i == 9);

  memcpy(buffer.buf + buffer.length, "90\r\n0\r\n\r\n", 9);
  buffer.length += 9;
  buffer.sequence_id++;

  out = hsh_parser_exec(&parser, &buffer, max_buf_capacity);

  munit_assert(out.type == HSH_TOK_BODY);
  munit_assert_memory_equal(out.len, "1234567890", &buffer.buf[out.index]);

  free(buffer.buf);

  return MUNIT_OK;
}

MunitResult test_parser_body_off_by_one(const MunitParameter params[], void *data) {
  (void)params;
  (void)data;

  // Small body missing 1 byte (pe == last_body_byte)
  char const *req_short =
      "POST /foo HTTP/1.1\r\nContent-Length: 16\r\n\r\naaaaaaaaaaaaaaa";
  struct hsh_parser_s parser = {0};
  struct hsh_buffer_s buffer = {0};
  setup_buffer_and_parser(&parser, &buffer, req_short);

  struct hsh_token_s out;
  int saw_body = 0;
  while ((out = hsh_parser_exec(&parser, &buffer, 1024)).type != HSH_TOK_NONE) {
    if (out.type == HSH_TOK_BODY) {
      saw_body = 1;
    }
  }
  munit_assert_false(saw_body);

  buffer.buf[buffer.length++] = 'a';
  buffer.sequence_id++;
  out = hsh_parser_exec(&parser, &buffer, 1024);
  munit_assert_int(out.type, ==, HSH_TOK_BODY);
  munit_assert_int(out.len, ==, 16);
  munit_assert_memory_equal(16, "aaaaaaaaaaaaaaaa", &buffer.buf[out.index]);
  free(buffer.buf);

  // Chunked body missing 1 byte (pe == last_body_byte)
  char const *chunk_short =
      "POST /c HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nabcd";
  memset(&parser, 0, sizeof(parser));
  memset(&buffer, 0, sizeof(buffer));
  setup_buffer_and_parser(&parser, &buffer, chunk_short);

  saw_body = 0;
  while ((out = hsh_parser_exec(&parser, &buffer, 1024)).type != HSH_TOK_NONE) {
    if (out.type == HSH_TOK_BODY) {
      saw_body = 1;
    }
  }
  munit_assert_false(saw_body);

  memcpy(buffer.buf + buffer.length, "e\r\n0\r\n\r\n", 8);
  buffer.length += 8;
  buffer.sequence_id++;

  out = hsh_parser_exec(&parser, &buffer, 1024);
  munit_assert_int(out.type, ==, HSH_TOK_BODY);
  munit_assert_int(out.len, ==, 5);
  munit_assert_memory_equal(5, "abcde", &buffer.buf[out.index]);

  out = hsh_parser_exec(&parser, &buffer, 1024);
  munit_assert_int(out.type, ==, HSH_TOK_BODY);
  munit_assert_int(out.len, ==, 0);

  free(buffer.buf);
  return MUNIT_OK;
}

MunitResult test_parser_malformed_request_error(const MunitParameter params[], void *data) {
  (void)params;
  (void)data;

  char const *bad = "INVALID\r\n\r\n";
  struct hsh_parser_s parser = {0};
  struct hsh_buffer_s buffer = {0};
  setup_buffer_and_parser(&parser, &buffer, bad);

  struct hsh_token_s out;
  int saw_err = 0;
  while ((out = hsh_parser_exec(&parser, &buffer, 1024)).type != HSH_TOK_NONE) {
    if (out.type == HSH_TOK_ERR) {
      saw_err = 1;
      break;
    }
  }
  munit_assert_true(saw_err);

  free(buffer.buf);
  return MUNIT_OK;
}
