#include "filesystem.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct {
  char *p;
  size_t n;
} Writer;
static void put(Writer *w, const char *f, ...) {
  if (!w->n)
    return;
  va_list a;
  va_start(a, f);
  int z = vsnprintf(w->p, w->n, f, a);
  va_end(a);
  if (z < 0 || (size_t)z >= w->n) {
    w->n = 0;
    return;
  }
  w->p += z;
  w->n -= (size_t)z;
}
static void quoted(Writer *w, const char *s) {
  put(w, "\"");
  for (; *s && w->n > 8; s++) {
    unsigned char c = (unsigned char)*s;
    if (c == '"' || c == '\\')
      put(w, "\\%c", c);
    else if (c == '\n')
      put(w, "\\n");
    else if (c == '\r')
      put(w, "\\r");
    else if (c == '\t')
      put(w, "\\t");
    else if (c < 32)
      put(w, "?");
    else
      put(w, "%c", c);
  }
  put(w, "\"");
}
static void error(char *e, size_t n, const char *m) {
  if (n)
    snprintf(e, n, "%s", m);
}
static int valid(const char *n) {
  size_t z = n ? strlen(n) : 0;
  if (!z || z > 64 || !strcmp(n, ".") || !strcmp(n, ".."))
    return 0;
  for (size_t i = 0; i < z; i++)
    if ((unsigned char)n[i] < 32 || n[i] == '/' || n[i] == '\\' || n[i] == ':')
      return 0;
  return 1;
}
static FsNode *child(FsNode *d, const char *n) {
  for (FsNode *x = d ? d->children : NULL; x; x = x->next)
    if (!strcmp(x->name, n))
      return x;
  return NULL;
}
int fs_init(FileSystem *f) {
  if (!f)
    return 0;
  memset(f, 0, sizeof(*f));
  f->root = (FsNode *)calloc(1, sizeof(FsNode));
  if (!f->root)
    return 0;
  strcpy(f->root->name, "Root");
  f->root->directory = 1;
  f->nodes = 1;
  return 1;
}
static void free_tree(FsNode *n) {
  while (n) {
    FsNode *next = n->next;
    free_tree(n->children);
    free(n->content);
    free(n);
    n = next;
  }
}
void fs_destroy(FileSystem *f) {
  if (f) {
    free_tree(f->root);
    memset(f, 0, sizeof(*f));
  }
}
FsNode *fs_resolve(FileSystem *f, const char *path) {
  if (!f || !f->root || !path)
    return NULL;
  while (*path == '/')
    path++;
  if (!*path)
    return f->root;
  FsNode *at = f->root;
  char seg[65];
  while (*path) {
    size_t n = 0;
    while (*path && *path != '/') {
      if (n >= 64)
        return NULL;
      seg[n++] = *path++;
    }
    seg[n] = 0;
    while (*path == '/')
      path++;
    if (!valid(seg) || !at->directory)
      return NULL;
    at = child(at, seg);
    if (!at)
      return NULL;
  }
  return at;
}
static int exists_name(FsNode *d, const char *n) { return child(d, n) != NULL; }
int fs_create(FileSystem *f, const char *path, const char *n, int dir, char *e,
              size_t cap) {
  if (!valid(n)) {
    error(e, cap, "Invalid name. Use 1–64 characters without path separators.");
    return 0;
  }
  FsNode *p = fs_resolve(f, path);
  if (!p || !p->directory) {
    error(e, cap, "Parent directory does not exist.");
    return 0;
  }
  if (exists_name(p, n)) {
    error(e, cap, "An item with that name already exists.");
    return 0;
  }
  if (f->nodes >= FS_NODE_LIMIT) {
    error(e, cap, "Simulated filesystem item limit reached.");
    return 0;
  }
  FsNode *x = (FsNode *)calloc(1, sizeof(*x));
  if (!x) {
    error(e, cap, "Unable to allocate filesystem entry.");
    return 0;
  }
  if (!dir) {
    x->content = (char *)calloc(1, 1);
    if (!x->content) {
      free(x);
      error(e, cap, "Unable to allocate text file.");
      return 0;
    }
  }
  strcpy(x->name, n);
  x->directory = dir;
  x->parent = p;
  x->modified = ++f->sequence;
  x->next = p->children;
  p->children = x;
  f->nodes++;
  return 1;
}
int fs_save(FileSystem *f, const char *path, const char *n, const char *c,
            char *e, size_t cap) {
  FsNode *p = fs_resolve(f, path), *x = child(p, n);
  if (!x || x->directory) {
    error(e, cap, "Text file not found.");
    return 0;
  }
  size_t z = strlen(c);
  if (z > FS_CONTENT_LIMIT) {
    error(e, cap, "File exceeds 4096 byte limit.");
    return 0;
  }
  if (f->used - x->size + z > FS_CAPACITY) {
    error(e, cap, "Simulated storage capacity exceeded.");
    return 0;
  }
  char *b = (char *)malloc(z + 1);
  if (!b) {
    error(e, cap, "Unable to allocate file content.");
    return 0;
  }
  memcpy(b, c, z + 1);
  free(x->content);
  x->content = b;
  f->used = f->used - x->size + z;
  x->size = z;
  x->modified = ++f->sequence;
  return 1;
}
int fs_rename(FileSystem *f, const char *path, const char *n, const char *nn,
              char *e, size_t cap) {
  FsNode *p = fs_resolve(f, path), *x = child(p, n);
  if (!x) {
    error(e, cap, "Item not found.");
    return 0;
  }
  if (!valid(nn)) {
    error(e, cap, "Invalid name.");
    return 0;
  }
  if (strcmp(n, nn) && exists_name(p, nn)) {
    error(e, cap, "An item with that name already exists.");
    return 0;
  }
  strcpy(x->name, nn);
  x->modified = ++f->sequence;
  return 1;
}
static size_t subtree_nodes(FsNode *x) {
  size_t n = 1;
  for (FsNode *c = x->children; c; c = c->next)
    n += subtree_nodes(c);
  return n;
}
static size_t subtree_bytes(FsNode *x) {
  size_t n = x->size;
  for (FsNode *c = x->children; c; c = c->next)
    n += subtree_bytes(c);
  return n;
}
int fs_delete(FileSystem *f, const char *path, const char *n, char *e,
              size_t cap) {
  FsNode *p = fs_resolve(f, path);
  if (!p || !p->directory) {
    error(e, cap, "Parent directory not found.");
    return 0;
  }
  FsNode *prev = NULL, *x = p->children;
  while (x && strcmp(x->name, n)) {
    prev = x;
    x = x->next;
  }
  if (!x) {
    error(e, cap, "Item not found.");
    return 0;
  }
  if (prev)
    prev->next = x->next;
  else
    p->children = x->next;
  f->used -= subtree_bytes(x);
  f->nodes -= subtree_nodes(x);
  x->next = NULL;
  free_tree(x);
  return 1;
}
static void path_of(const FsNode *x, char *out, size_t cap) {
  if (!x || x->parent == NULL) {
    snprintf(out, cap, "/");
    return;
  }
  char tmp[1024];
  path_of(x->parent, tmp, sizeof(tmp));
  if (!strcmp(tmp, "/"))
    snprintf(out, cap, "/%s", x->name);
  else
    snprintf(out, cap, "%s/%s", tmp, x->name);
}
static void entry_json(Writer *w, const FsNode *x) {
  char p[1024];
  path_of(x, p, sizeof(p));
  put(w, "{\"name\":");
  quoted(w, x->name);
  put(w, ",\"type\":\"%s\",\"size\":%lu,\"modified\":%u,\"path\":",
      x->directory ? "folder" : "text", (unsigned long)x->size, x->modified);
  quoted(w, p);
  if (!x->directory) {
    put(w, ",\"content\":");
    quoted(w, x->content ? x->content : "");
  }
  put(w, "}");
}
static void tree_json(Writer *w, const FsNode *x) {
  char p[1024];
  path_of(x, p, sizeof(p));
  put(w, "{\"name\":");
  quoted(w, x->name);
  put(w, ",\"path\":");
  quoted(w, p);
  put(w, ",\"type\":\"%s\",\"children\":[", x->directory ? "folder" : "text");
  size_t i = 0;
  for (const FsNode *c = x->children; c; c = c->next)
    put(w, "%s", i++ ? "," : ""), tree_json(w, c);
  put(w, "]}");
}
static int list_nodes(const FileSystem *f, const FsNode *d, const char *path,
                      char *out, size_t cap) {
  if (!d || !d->directory)
    return 0;
  Writer w = {out, cap};
  out[0] = 0;
  put(&w, "{\"path\":");
  quoted(&w, path);
  put(&w, ",\"entries\":[");
  size_t i = 0;
  for (const FsNode *x = d->children; x; x = x->next) {
    if (i++)
      put(&w, ",");
    entry_json(&w, x);
  }
  put(&w, "],\"used\":%lu,\"capacity\":%u,\"tree\":",
      (unsigned long)f->used, FS_CAPACITY);
  tree_json(&w, f->root);
  put(&w, "}");
  return w.n != 0;
}
int fs_list_json(const FileSystem *f, const char *path, char *out, size_t cap) {
  if (!f)
    return 0;
  FsNode *d = fs_resolve((FileSystem *)f, path);
  return list_nodes(f, d, path, out, cap);
}
static int contains_ci(const char *s, const char *q) {
  size_t n = strlen(q);
  if (!n)
    return 1;
  for (; *s; s++) {
    size_t i = 0;
    while (i < n && s[i] &&
           tolower((unsigned char)s[i]) == tolower((unsigned char)q[i]))
      i++;
    if (i == n)
      return 1;
  }
  return 0;
}
static void search_walk(Writer *w, const FsNode *d, const char *q,
                        size_t *count) {
  for (const FsNode *x = d->children; x; x = x->next) {
    if (contains_ci(x->name, q)) {
      if ((*count)++)
        put(w, ",");
      entry_json(w, x);
    }
    if (x->directory)
      search_walk(w, x, q, count);
  }
}
int fs_search_json(const FileSystem *f, const char *q, char *out, size_t cap) {
  if (!f || !q)
    return 0;
  Writer w = {out, cap};
  out[0] = 0;
  put(&w, "{\"query\":");
  quoted(&w, q);
  put(&w, ",\"results\":[");
  size_t n = 0;
  search_walk(&w, f->root, q, &n);
  put(&w, "]}");
  return w.n != 0;
}
