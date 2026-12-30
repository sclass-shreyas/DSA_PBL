#include "request_json.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  const char *input;
  size_t length;
  size_t position;
} Parser;

static void skip_space(Parser *p) {
  while (p->position < p->length &&
         (p->input[p->position] == ' ' || p->input[p->position] == '\t' ||
          p->input[p->position] == '\r' || p->input[p->position] == '\n'))
    p->position++;
}

static int hex4(Parser *p, unsigned *value) {
  unsigned result = 0;
  for (int i = 0; i < 4; i++) {
    if (p->position >= p->length)
      return 0;
    unsigned char c = (unsigned char)p->input[p->position++];
    result <<= 4;
    if (c >= '0' && c <= '9')
      result |= c - '0';
    else if (c >= 'a' && c <= 'f')
      result |= c - 'a' + 10;
    else if (c >= 'A' && c <= 'F')
      result |= c - 'A' + 10;
    else
      return 0;
  }
  *value = result;
  return 1;
}

static int append_utf8(char *out, size_t capacity, size_t *used,
                       unsigned codepoint) {
  unsigned char bytes[4];
  size_t count;
  if (codepoint == 0 || codepoint > 0x10ffff ||
      (codepoint >= 0xd800 && codepoint <= 0xdfff))
    return 0;
  if (codepoint <= 0x7f) {
    bytes[0] = (unsigned char)codepoint;
    count = 1;
  } else if (codepoint <= 0x7ff) {
    bytes[0] = (unsigned char)(0xc0 | (codepoint >> 6));
    bytes[1] = (unsigned char)(0x80 | (codepoint & 0x3f));
    count = 2;
  } else if (codepoint <= 0xffff) {
    bytes[0] = (unsigned char)(0xe0 | (codepoint >> 12));
    bytes[1] = (unsigned char)(0x80 | ((codepoint >> 6) & 0x3f));
    bytes[2] = (unsigned char)(0x80 | (codepoint & 0x3f));
    count = 3;
  } else {
    bytes[0] = (unsigned char)(0xf0 | (codepoint >> 18));
    bytes[1] = (unsigned char)(0x80 | ((codepoint >> 12) & 0x3f));
    bytes[2] = (unsigned char)(0x80 | ((codepoint >> 6) & 0x3f));
    bytes[3] = (unsigned char)(0x80 | (codepoint & 0x3f));
    count = 4;
  }
  if (*used + count >= capacity)
    return 0;
  memcpy(out + *used, bytes, count);
  *used += count;
  return 1;
}

static int parse_string(Parser *p, char *out, size_t capacity) {
  size_t used = 0;
  if (p->position >= p->length || p->input[p->position++] != '"')
    return 0;
  while (p->position < p->length) {
    unsigned char c = (unsigned char)p->input[p->position++];
    if (c == '"') {
      if (!capacity || used >= capacity)
        return 0;
      out[used] = '\0';
      return 1;
    }
    if (c < 0x20)
      return 0;
    if (c == '\\') {
      if (p->position >= p->length)
        return 0;
      c = (unsigned char)p->input[p->position++];
      switch (c) {
      case '"':
      case '\\':
      case '/':
        if (used + 1 >= capacity)
          return 0;
        out[used++] = (char)c;
        break;
      case 'b':
        if (used + 1 >= capacity)
          return 0;
        out[used++] = '\b';
        break;
      case 'f':
        if (used + 1 >= capacity)
          return 0;
        out[used++] = '\f';
        break;
      case 'n':
        if (used + 1 >= capacity)
          return 0;
        out[used++] = '\n';
        break;
      case 'r':
        if (used + 1 >= capacity)
          return 0;
        out[used++] = '\r';
        break;
      case 't':
        if (used + 1 >= capacity)
          return 0;
        out[used++] = '\t';
        break;
      case 'u': {
        unsigned cp;
        if (!hex4(p, &cp))
          return 0;
        if (cp >= 0xd800 && cp <= 0xdbff) {
          unsigned low;
          if (p->position + 2 > p->length || p->input[p->position++] != '\\' ||
              p->input[p->position++] != 'u' || !hex4(p, &low) ||
              low < 0xdc00 || low > 0xdfff)
            return 0;
          cp = 0x10000 + ((cp - 0xd800) << 10) + (low - 0xdc00);
        }
        if (!append_utf8(out, capacity, &used, cp))
          return 0;
        break;
      }
      default:
        return 0;
      }
    } else {
      /* Keep valid UTF-8 bytes intact; reject malformed continuation bytes. */
      size_t extra = c < 0x80 ? 0
                              : (c >= 0xc2 && c <= 0xdf   ? 1
                                 : c >= 0xe0 && c <= 0xef ? 2
                                 : c >= 0xf0 && c <= 0xf4 ? 3
                                                          : 99);
      if (extra == 99 || p->position + extra > p->length ||
          used + extra + 1 >= capacity)
        return 0;
      out[used++] = (char)c;
      for (size_t i = 0; i < extra; i++) {
        unsigned char tail = (unsigned char)p->input[p->position++];
        if ((tail & 0xc0) != 0x80)
          return 0;
        if (i == 0 && ((c == 0xe0 && tail < 0xa0) ||
                       (c == 0xed && tail >= 0xa0) ||
                       (c == 0xf0 && tail < 0x90) ||
                       (c == 0xf4 && tail >= 0x90)))
          return 0;
        out[used++] = (char)tail;
      }
    }
  }
  return 0;
}

static int parse_value(Parser *p, RequestJsonField *field) {
  skip_space(p);
  if (p->position >= p->length)
    return 0;
  char c = p->input[p->position];
  if (c == '"') {
    field->type = REQUEST_JSON_STRING;
    return parse_string(p, field->value, sizeof(field->value));
  }
  if (c == 't' && p->length - p->position >= 4 &&
      memcmp(p->input + p->position, "true", 4) == 0) {
    field->type = REQUEST_JSON_TRUE;
    strcpy(field->value, "true");
    p->position += 4;
    return 1;
  }
  if (c == 'f' && p->length - p->position >= 5 &&
      memcmp(p->input + p->position, "false", 5) == 0) {
    field->type = REQUEST_JSON_FALSE;
    strcpy(field->value, "false");
    p->position += 5;
    return 1;
  }
  if (c == 'n' && p->length - p->position >= 4 &&
      memcmp(p->input + p->position, "null", 4) == 0) {
    field->type = REQUEST_JSON_NULL;
    strcpy(field->value, "null");
    p->position += 4;
    return 1;
  }
  size_t start = p->position;
  if (c == '-')
    p->position++;
  if (p->position >= p->length)
    return 0;
  if (p->input[p->position] == '0')
    p->position++;
  else {
    if (p->input[p->position] < '1' || p->input[p->position] > '9')
      return 0;
    while (p->position < p->length &&
           isdigit((unsigned char)p->input[p->position]))
      p->position++;
  }
  field->integer = 1;
  if (p->position < p->length && p->input[p->position] == '.') {
    field->integer = 0;
    p->position++;
    size_t fraction = p->position;
    while (p->position < p->length &&
           isdigit((unsigned char)p->input[p->position]))
      p->position++;
    if (fraction == p->position)
      return 0;
  }
  if (p->position < p->length &&
      (p->input[p->position] == 'e' || p->input[p->position] == 'E')) {
    field->integer = 0;
    p->position++;
    if (p->position < p->length &&
        (p->input[p->position] == '+' || p->input[p->position] == '-'))
      p->position++;
    size_t exponent = p->position;
    while (p->position < p->length &&
           isdigit((unsigned char)p->input[p->position]))
      p->position++;
    if (exponent == p->position)
      return 0;
  }
  size_t len = p->position - start;
  if (!len || len >= sizeof(field->value))
    return 0;
  memcpy(field->value, p->input + start, len);
  field->value[len] = '\0';
  field->type = REQUEST_JSON_NUMBER;
  return 1;
}

int request_json_parse(const char *input, size_t length,
                       RequestJsonObject *out) {
  if (!input || !out)
    return 0;
  memset(out, 0, sizeof(*out));
  Parser p = {input, length, 0};
  skip_space(&p);
  if (p.position >= p.length || p.input[p.position++] != '{')
    return 0;
  skip_space(&p);
  if (p.position < p.length && p.input[p.position] == '}')
    p.position++;
  else
    for (;;) {
      if (out->count == REQUEST_JSON_FIELDS)
        return 0;
      RequestJsonField field;
      memset(&field, 0, sizeof(field));
      if (!parse_string(&p, field.key, sizeof(field.key)))
        return 0;
      for (size_t i = 0; i < out->count; i++)
        if (strcmp(out->fields[i].key, field.key) == 0)
          return 0;
      skip_space(&p);
      if (p.position >= p.length || p.input[p.position++] != ':')
        return 0;
      if (!parse_value(&p, &field))
        return 0;
      out->fields[out->count++] = field;
      skip_space(&p);
      if (p.position >= p.length)
        return 0;
      char separator = p.input[p.position++];
      if (separator == '}')
        break;
      if (separator != ',')
        return 0;
      skip_space(&p);
    }
  skip_space(&p);
  return p.position == p.length;
}

const RequestJsonField *request_json_get(const RequestJsonObject *object,
                                         const char *key) {
  if (!object || !key)
    return NULL;
  for (size_t i = 0; i < object->count; i++)
    if (strcmp(object->fields[i].key, key) == 0)
      return &object->fields[i];
  return NULL;
}

int request_json_string(const RequestJsonObject *object, const char *key,
                        char *out, size_t capacity) {
  const RequestJsonField *field = request_json_get(object, key);
  if (!field || field->type != REQUEST_JSON_STRING || !out ||
      strlen(field->value) >= capacity)
    return 0;
  memcpy(out, field->value, strlen(field->value) + 1);
  return 1;
}

int request_json_integer(const RequestJsonObject *object, const char *key,
                         int *out) {
  const RequestJsonField *field = request_json_get(object, key);
  if (!field || field->type != REQUEST_JSON_NUMBER || !field->integer || !out)
    return 0;
  errno = 0;
  char *end = NULL;
  long value = strtol(field->value, &end, 10);
  if (errno || !end || *end || value < INT_MIN || value > INT_MAX)
    return 0;
  *out = (int)value;
  return 1;
}

int request_json_present(const RequestJsonObject *object, const char *key) {
  return request_json_get(object, key) != NULL;
}

int request_json_boolean(const RequestJsonObject *object, const char *key,
                         int *out) {
  const RequestJsonField *field = request_json_get(object, key);
  if (!field || !out ||
      (field->type != REQUEST_JSON_TRUE && field->type != REQUEST_JSON_FALSE))
    return 0;
  *out = field->type == REQUEST_JSON_TRUE;
  return 1;
}
