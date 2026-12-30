#ifndef OSCOPE_REQUEST_JSON_H
#define OSCOPE_REQUEST_JSON_H

#include <stddef.h>

#define REQUEST_JSON_FIELDS 64
#define REQUEST_JSON_VALUE 8192
#define REQUEST_JSON_KEY 64

typedef enum {
  REQUEST_JSON_STRING,
  REQUEST_JSON_NUMBER,
  REQUEST_JSON_TRUE,
  REQUEST_JSON_FALSE,
  REQUEST_JSON_NULL
} RequestJsonType;

typedef struct {
  char key[REQUEST_JSON_KEY];
  char value[REQUEST_JSON_VALUE];
  RequestJsonType type;
  int integer;
} RequestJsonField;

typedef struct {
  RequestJsonField fields[REQUEST_JSON_FIELDS];
  size_t count;
} RequestJsonObject;

/* Parses one complete flat JSON object. Rejects duplicate keys, composites,
 * malformed escapes/numbers, invalid UTF-8 escapes, and trailing input. */
int request_json_parse(const char *input, size_t length,
                       RequestJsonObject *out);
const RequestJsonField *request_json_get(const RequestJsonObject *object,
                                         const char *key);
int request_json_string(const RequestJsonObject *object, const char *key,
                        char *out, size_t capacity);
int request_json_integer(const RequestJsonObject *object, const char *key,
                         int *out);
int request_json_present(const RequestJsonObject *object, const char *key);
int request_json_boolean(const RequestJsonObject *object, const char *key,
                         int *out);

#endif
