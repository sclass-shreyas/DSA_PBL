#define WIN32_LEAN_AND_MEAN
#include "core/request_json.h"
#include "core/simulation.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <winsock2.h>
#include <ws2tcpip.h>

#define BODY_MAX 8192
#define RESPONSE_MAX (4u * 1024u * 1024u)
static char assets[512] = "frontend";
static RequestJsonObject request_object;
static void send_all(SOCKET s, const char *p, size_t n) {
  while (n) {
    int k = send(s, p, (int)(n > 32768 ? 32768 : n), 0);
    if (k <= 0)
      return;
    p += k;
    n -= (size_t)k;
  }
}
static void respond(SOCKET s, int code, const char *type, const char *body,
                    size_t n) {
  (void)n;
  n = strlen(body);
  char h[512];
  const char *label = code == 200   ? "OK"
                      : code == 201 ? "Created"
                      : code == 400 ? "Bad Request"
                      : code == 403 ? "Forbidden"
                      : code == 404 ? "Not Found"
                      : code == 409 ? "Conflict"
                                    : "Internal Server Error";
  int z = snprintf(h, sizeof(h),
                   "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: "
                   "%lu\r\nCache-Control: no-store\r\nConnection: "
                   "close\r\nX-Content-Type-Options: nosniff\r\n\r\n",
                   code, label, type, (unsigned long)n);
  send_all(s, h, (size_t)z);
  send_all(s, body, n);
}
static int field_string(const char *json, const char *key, char *out,
                        size_t cap) {
  (void)json;
  return request_json_string(&request_object, key, out, cap);
}
static int field_int(const char *json, const char *key, int *value) {
  (void)json;
  return request_json_integer(&request_object, key, value);
}
static int field_present(const char *json, const char *key) {
  (void)json;
  return request_json_present(&request_object, key);
}
static int header_value(const char *headers, const char *name, char *out,
                        size_t cap) {
  size_t n = strlen(name);
  const char *p = headers;
  while (*p) {
    const char *end = strstr(p, "\r\n");
    if (!end)
      break;
    int matches = (size_t)(end - p) > n;
    for (size_t i = 0; matches && i < n; i++)
      matches = tolower((unsigned char)p[i]) ==
                tolower((unsigned char)name[i]);
    if (matches && p[n] == ':') {
      p += n + 1;
      while (p < end && isspace((unsigned char)*p))
        p++;
      size_t z = (size_t)(end - p);
      if (z >= cap)
        z = cap - 1;
      memcpy(out, p, z);
      out[z] = 0;
      return 1;
    }
    p = end + 2;
  }
  return 0;
}
static void handle(SOCKET c, Simulation *s, int port) {
  char req[BODY_MAX + 8192];
  size_t have = 0;
  int end = -1;
  while (have < sizeof(req) - 1) {
    int k = recv(c, req + have, (int)(sizeof(req) - 1 - have), 0);
    if (k <= 0)
      break;
    have += (size_t)k;
    req[have] = 0;
    if (end < 0) {
      char *p = strstr(req, "\r\n\r\n");
      if (p)
        end = (int)(p - req) + 4;
    }
    if (end >= 0) {
      int clen = 0;
      char *ch = strstr(req, "Content-Length:");
      if (ch)
        clen = atoi(ch + 15);
      if (have >= (size_t)end + (size_t)clen)
        break;
      if (clen > (int)BODY_MAX)
        break;
    }
  }
  if (end < 0) {
    respond(c, 400, "application/json",
            "{\"error\":\"Malformed HTTP request\"}", 36);
    return;
  }
  req[have] = 0;
  char method[8] = {0}, path[512] = {0};
  sscanf(req, "%7s %511s", method, path);
  char *body = req + end;
  size_t blen = have - (size_t)end;
  char content[128] = "", origin[256] = "";
  header_value(req, "Content-Type", content, sizeof(content));
  header_value(req, "Origin", origin, sizeof(origin));
  if (!strcmp(method, "GET") && !strcmp(path, "/api/state")) {
    char *out = (char *)malloc(RESPONSE_MAX);
    if (!out) {
      respond(c, 500, "application/json", "{\"error\":\"Out of memory\"}", 25);
      return;
    }
    if (!simulation_state_json(s, out, RESPONSE_MAX))
      respond(c, 500, "application/json",
              "{\"error\":\"State serialization overflow\"}", 42);
    else
      respond(c, 200, "application/json", out, strlen(out));
    free(out);
    return;
  }
  if (!strcmp(method, "GET")) {
    const char *file = NULL;
    if (!strcmp(path, "/") || !strcmp(path, "/index.html"))
      file = "index.html";
    else if (!strcmp(path, "/app.js"))
      file = "app.js";
    else if (!strcmp(path, "/style.css"))
      file = "style.css";
    if (!file) {
      respond(c, 404, "text/plain", "Not found", 9);
      return;
    }
    char full[1024];
    snprintf(full, sizeof(full), "%s/%s", assets, file);
    FILE *f = fopen(full, "rb");
    if (!f) {
      respond(c, 404, "text/plain", "Frontend file missing", 21);
      return;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    rewind(f);
    char *data = (char *)malloc((size_t)sz + 1);
    if (!data) {
      fclose(f);
      respond(c, 500, "text/plain", "Out of memory", 13);
      return;
    }
    size_t got = fread(data, 1, (size_t)sz, f);
    data[got] = 0;
    fclose(f);
    respond(c, 200,
            !strcmp(file, "app.js")      ? "text/javascript"
            : !strcmp(file, "style.css") ? "text/css"
                                         : "text/html; charset=utf-8",
            data, got);
    free(data);
    return;
  }
  if (strcmp(method, "POST")) {
    respond(c, 404, "application/json", "{\"error\":\"Unknown route\"}", 25);
    return;
  }
  if (origin[0]) {
    char allowed1[64], allowed2[64];
    snprintf(allowed1, sizeof(allowed1), "http://127.0.0.1:%d", port);
    snprintf(allowed2, sizeof(allowed2), "http://localhost:%d", port);
    if (strcmp(origin, allowed1) && strcmp(origin, allowed2)) {
      respond(c, 403, "application/json", "{\"error\":\"Origin rejected\"}",
              28);
      return;
    }
  }
  if (strncmp(content, "application/json", 16)) {
    respond(c, 400, "application/json",
            "{\"error\":\"Content-Type must be application/json\"}", 51);
    return;
  }
  if (blen > BODY_MAX) {
    respond(c, 400, "application/json",
            "{\"error\":\"Request body too large\"}", 34);
    return;
  }
  if (blen < 2) {
    respond(c, 400, "application/json", "{\"error\":\"Expected JSON object\"}",
            33);
    return;
  }
  body[blen] = 0;
  if (body[0] != '{' || body[blen - 1] != '}') {
    respond(c, 400, "application/json", "{\"error\":\"Expected JSON object\"}",
            33);
    return;
  }
  if (!request_json_parse(body, blen, &request_object)) {
    respond(c, 400, "application/json",
            "{\"error\":\"Malformed or unsupported JSON object\"}", 48);
    return;
  }
  if (!strncmp(path, "/api/file-lock/", 15)) {
    char *json=(char *)malloc(RESPONSE_MAX);
    if(!json){respond(c,500,"application/json","{\"error\":\"Out of memory\"}",25);return;}
    char error[160]="Invalid file-lock request",role[16],policy[32],resource[FILE_LOCK_PATH];
    int pid=-1,ok=0;
    if(!strcmp(path,"/api/file-lock/state"))ok=file_locks_state_json(&s->concurrency.files,json,RESPONSE_MAX);
    else if(!strcmp(path,"/api/file-lock/reset")){
      if(!field_string(body,"policy",policy,sizeof(policy))||(strcmp(policy,"reader_preference")&&strcmp(policy,"writer_preference")))snprintf(error,sizeof(error),"policy must be reader_preference or writer_preference");
      else{file_locks_reset(&s->concurrency.files,!strcmp(policy,"reader_preference"));ok=file_locks_state_json(&s->concurrency.files,json,RESPONSE_MAX);}
    }else if(!strcmp(path,"/api/file-lock/request")){
      if(!field_int(body,"pid",&pid)||!field_string(body,"path",resource,sizeof(resource))||!field_string(body,"role",role,sizeof(role))||(strcmp(role,"reader")&&strcmp(role,"writer")))snprintf(error,sizeof(error),"pid, file path and reader/writer role are required");
      else{
        PCB *process=NULL;for(size_t i=0;i<s->process_count;i++)if(s->pcbs[i].pid==pid&&strcmp(s->pcbs[i].state,"TERMINATED")){process=&s->pcbs[i];break;}
        FsNode *file=fs_resolve(&s->filesystem,resource);
        if(!process||strncmp(process->name,"Text Editor",11))snprintf(error,sizeof(error),"Open Text Editor process not found; reopen the file");
        else if(!file||file->directory)snprintf(error,sizeof(error),"Virtual file not found");
        else ok=file_lock_request(&s->concurrency.files,pid,resource,!strcmp(role,"reader"),s->clock,error,sizeof(error));
      }
      if(ok)ok=file_locks_state_json(&s->concurrency.files,json,RESPONSE_MAX);
    }else if(!strcmp(path,"/api/file-lock/release")){
      if(!field_int(body,"pid",&pid))snprintf(error,sizeof(error),"process pid is required");
      else ok=file_lock_release(&s->concurrency.files,pid,s->clock,error,sizeof(error));
      if(ok)ok=file_locks_state_json(&s->concurrency.files,json,RESPONSE_MAX);
    }else snprintf(error,sizeof(error),"Unknown file-lock route");
    if(ok)respond(c,200,"application/json",json,strlen(json));
    else{char response[512];snprintf(response,sizeof(response),"{\"error\":\"%s\"}",error);respond(c,400,"application/json",response,strlen(response));}
    free(json);return;
  }
  if (!strcmp(path, "/api/guide/reset")) {
    char error[128] = "Could not initialize shared document";
    const char *starter = "Shared document for the Readers-Writers walkthrough.\n\nReaders may access this note together. A writer needs exclusive access.\n";
    (void)fs_create(&s->filesystem, "/", "Shared Notes.txt", 0,
                    error, sizeof(error));
    if (!fs_save(&s->filesystem, "/", "Shared Notes.txt", starter,
                 error, sizeof(error))) {
      respond(c, 400, "application/json",
              "{\"error\":\"Guide file could not be saved\"}", 42);
      return;
    }
    rw_reset(&s->concurrency.rw, 1);
    char *json = (char *)malloc(RESPONSE_MAX);
    if (!json) {
      respond(c, 500, "application/json", "{\"error\":\"Out of memory\"}", 25);
      return;
    }
    int guide_ok = rw_state_json(&s->concurrency.rw, json, RESPONSE_MAX);
    respond(c, guide_ok ? 200 : 500, "application/json", json, strlen(json));
    free(json);
    return;
  }
  if (!strncmp(path, "/api/concurrency/", 17)) {
    char *json = (char *)malloc(RESPONSE_MAX);
    if (!json) {
      respond(c, 500, "application/json", "{\"error\":\"Out of memory\"}", 25);
      return;
    }
    int ok = 1, id = -1;
    char error[128] = "Invalid concurrency request", mode[32], role[16];
    if (!strcmp(path, "/api/concurrency/rw/state"))
      ok = rw_state_json(&s->concurrency.rw, json, RESPONSE_MAX);
    else if (!strcmp(path, "/api/concurrency/rw/reset")) {
      if (!field_string(body, "policy", mode, sizeof(mode)) ||
          (strcmp(mode, "reader_preference") &&
           strcmp(mode, "writer_preference"))) {
        ok = 0;
        strcpy(error, "policy must be reader_preference or writer_preference");
      } else {
        rw_reset(&s->concurrency.rw, !strcmp(mode, "reader_preference"));
        ok = rw_state_json(&s->concurrency.rw, json, RESPONSE_MAX);
      }
    } else if (!strcmp(path, "/api/concurrency/rw/start")) {
      if (!field_string(body, "role", role, sizeof(role)) ||
          (strcmp(role, "reader") && strcmp(role, "writer"))) {
        ok = 0;
        strcpy(error, "role must be reader or writer");
      } else
        ok = rw_start(&s->concurrency.rw, !strcmp(role, "reader"), error,
                      sizeof(error));
      if (ok)
        ok = rw_state_json(&s->concurrency.rw, json, RESPONSE_MAX);
    } else if (!strcmp(path, "/api/concurrency/rw/request")) {
      if (!field_string(body, "role", role, sizeof(role)) ||
          !field_int(body, "pid", &id) ||
          (strcmp(role, "reader") && strcmp(role, "writer"))) {
        ok = 0;
        strcpy(error, "role and process pid are required");
      } else {
        int found = 0;
        for (size_t i = 0; i < s->process_count; i++)
          if (s->pcbs[i].pid == id &&
              strcmp(s->pcbs[i].state, "TERMINATED") != 0) found = 1;
        if (!found) {
          ok = 0;
          strcpy(error, "Open Text Editor process not found; reopen the editor");
        } else {
          ok = rw_start_as(&s->concurrency.rw, !strcmp(role, "reader"), id,
                           error, sizeof(error));
          if (ok) rw_step(&s->concurrency.rw);
        }
      }
      if (ok) ok = rw_state_json(&s->concurrency.rw, json, RESPONSE_MAX);
    } else if (!strcmp(path, "/api/concurrency/rw/release")) {
      if (!field_string(body, "role", role, sizeof(role)) ||
          !field_int(body, "pid", &id) ||
          (strcmp(role, "reader") && strcmp(role, "writer"))) {
        ok = 0;
        strcpy(error, "role and process pid are required");
      } else {
        rw_stop(&s->concurrency.rw, !strcmp(role, "reader"), id);
        rw_step(&s->concurrency.rw);
      }
      if (ok) ok = rw_state_json(&s->concurrency.rw, json, RESPONSE_MAX);
    } else if (!strcmp(path, "/api/concurrency/rw/stop")) {
      if (!field_string(body, "role", role, sizeof(role)) ||
          !field_int(body, "id", &id) ||
          (strcmp(role, "reader") && strcmp(role, "writer"))) {
        ok = 0;
        strcpy(error, "role and participant id are required");
      } else {
        rw_stop(&s->concurrency.rw, !strcmp(role, "reader"), id);
        ok = rw_state_json(&s->concurrency.rw, json, RESPONSE_MAX);
      }
    } else if (!strcmp(path, "/api/concurrency/rw/step")) {
      rw_step(&s->concurrency.rw);
      ok = rw_state_json(&s->concurrency.rw, json, RESPONSE_MAX);
    } else if (!strcmp(path, "/api/concurrency/dp/state"))
      ok = dining_state_json(&s->concurrency.dining, json, RESPONSE_MAX);
    else if (!strcmp(path, "/api/concurrency/dp/reset")) {
      if (!field_string(body, "strategy", mode, sizeof(mode)) ||
          (strcmp(mode, "naive") && strcmp(mode, "resource_order"))) {
        ok = 0;
        strcpy(error, "strategy must be naive or resource_order");
      } else {
        dining_reset(&s->concurrency.dining, !strcmp(mode, "resource_order"));
        ok = dining_state_json(&s->concurrency.dining, json, RESPONSE_MAX);
      }
    } else if (!strcmp(path, "/api/concurrency/dp/start")) {
      int all = 0;
      if (field_int(body, "id", &id))
        dining_start(&s->concurrency.dining, id);
      else if (request_json_boolean(&request_object, "all", &all) && all)
        dining_start(&s->concurrency.dining, -1);
      else {
        ok = 0;
        strcpy(error, "id or all:true is required");
      }
      if (ok)
        ok = dining_state_json(&s->concurrency.dining, json, RESPONSE_MAX);
    } else if (!strcmp(path, "/api/concurrency/dp/stop")) {
      if (!field_int(body, "id", &id)) {
        ok = 0;
        strcpy(error, "philosopher id is required");
      } else {
        dining_stop(&s->concurrency.dining, id);
        ok = dining_state_json(&s->concurrency.dining, json, RESPONSE_MAX);
      }
    } else if (!strcmp(path, "/api/concurrency/dp/step")) {
      dining_step(&s->concurrency.dining);
      ok = dining_state_json(&s->concurrency.dining, json, RESPONSE_MAX);
    } else {
      free(json);
      respond(c, 404, "application/json",
              "{\"error\":\"Unknown concurrency route\"}", 38);
      return;
    }
    if (!ok) {
      char ejson[256];
      snprintf(ejson, sizeof(ejson), "{\"error\":\"%s\"}", error);
      respond(c, 400, "application/json", ejson, strlen(ejson));
    } else
      respond(c, 200, "application/json", json, strlen(json));
    free(json);
    return;
  }
  char error[192] = "Invalid request", name[64], algo[24], vpath[512], kind[16],
       new_name[65], content_text[FS_CONTENT_LIMIT + 1], query[128];
  int a, b, pid, status = 200, ok = 0;
  if (!strncmp(path, "/api/fs/", 8)) {
    char *out = (char *)malloc(RESPONSE_MAX);
    if (!out) {
      respond(c, 500, "application/json", "{\"error\":\"Out of memory\"}", 25);
      return;
    }
    if (!strcmp(path, "/api/fs/list")) {
      if (!field_string(body, "path", vpath, sizeof(vpath)))
        strcpy(vpath, "/");
      ok = fs_list_json(&s->filesystem, vpath, out, RESPONSE_MAX);
      if (!ok)
        strcpy(error, "Virtual directory not found.");
    } else if (!strcmp(path, "/api/fs/search")) {
      if (!field_string(body, "query", query, sizeof(query))) {
        strcpy(error, "Search query is required");
      } else
        ok = fs_search_json(&s->filesystem, query, out, RESPONSE_MAX);
    } else if (!strcmp(path, "/api/fs/create")) {
      if (!field_string(body, "path", vpath, sizeof(vpath)) ||
          !field_string(body, "name", name, sizeof(name)) ||
          !field_string(body, "type", kind, sizeof(kind)))
        strcpy(error, "path, name and type are required");
      else if (strcmp(kind, "folder") && strcmp(kind, "text"))
        strcpy(error, "type must be folder or text");
      else
        ok = fs_create(&s->filesystem, vpath, name, !strcmp(kind, "folder"),
                       error, sizeof(error));
    } else if (!strcmp(path, "/api/fs/save")) {
      if (!field_string(body, "path", vpath, sizeof(vpath)) ||
          !field_string(body, "name", name, sizeof(name)) ||
          !field_string(body, "content", content_text, sizeof(content_text)))
        strcpy(error, "path, name and content are required");
      else
        ok = fs_save(&s->filesystem, vpath, name, content_text, error,
                     sizeof(error));
    } else if (!strcmp(path, "/api/fs/rename")) {
      if (!field_string(body, "path", vpath, sizeof(vpath)) ||
          !field_string(body, "name", name, sizeof(name)) ||
          !field_string(body, "newName", new_name, sizeof(new_name)))
        strcpy(error, "path, name and newName are required");
      else
        ok = fs_rename(&s->filesystem, vpath, name, new_name, error,
                       sizeof(error));
    } else if (!strcmp(path, "/api/fs/delete")) {
      if (!field_string(body, "path", vpath, sizeof(vpath)) ||
          !field_string(body, "name", name, sizeof(name)))
        strcpy(error, "path and name are required");
      else
        ok = fs_delete(&s->filesystem, vpath, name, error, sizeof(error));
    } else {
      free(out);
      respond(c, 404, "application/json",
              "{\"error\":\"Unknown filesystem route\"}", 37);
      return;
    }
    if (!ok) {
      int ec = (!strncmp(error, "Item not found", 14) ||
                !strncmp(error, "Text file not found", 19) ||
                !strncmp(error, "Parent directory does not exist", 31) ||
                !strncmp(error, "Virtual directory not found", 27))
                   ? 404
               : (strstr(error, "already exists") ||
                  strstr(error, "capacity exceeded"))
                   ? 409
                   : 400;
      char json[512];
      snprintf(json, sizeof(json), "{\"error\":\"%s\"}", error);
      respond(c, ec, "application/json", json, strlen(json));
    } else {
      if (strncmp(path, "/api/fs/search", 14) &&
          !fs_list_json(&s->filesystem, vpath, out, RESPONSE_MAX)) {
        respond(c, 404, "application/json",
                "{\"error\":\"Directory not found\"}", 33);
      } else
        respond(c, 200, "application/json", out, strlen(out));
    }
    free(out);
    return;
  }
  if (!strcmp(path, "/api/processes")) {
    if (!field_string(body, "name", name, sizeof(name)) ||
        !field_int(body, "burst", &a)) {
      strcpy(error, "name and integer burst are required");
    } else if (field_present(body, "priority") &&
               !field_int(body, "priority", &b)) {
      strcpy(error, "priority must be an integer");
    } else {
      if (!field_present(body, "priority"))
        b = 5;
      ok = simulation_create(s, name, a, b, &pid, error, sizeof(error));
      status = 201;
    }
  } else if (!strcmp(path, "/api/kill")) {
    ok = field_int(body, "pid", &a) &&
         simulation_kill(s, a, error, sizeof(error));
  } else if (!strcmp(path, "/api/tick"))
    ok = simulation_tick(s, error, sizeof(error));
  else if (!strcmp(path, "/api/reset"))
    ok = simulation_reset(s, error, sizeof(error));
  else if (!strcmp(path, "/api/demo"))
    ok = simulation_demo(s, error, sizeof(error));
  else if (!strcmp(path, "/api/config")) {
    if (!field_string(body, "algorithm", algo, sizeof(algo)) ||
        !field_int(body, "quantum", &a))
      strcpy(error, "algorithm and integer quantum are required");
    else
      ok = simulation_configure(s, algo, a, error, sizeof(error));
  } else {
    respond(c, 404, "application/json", "{\"error\":\"Unknown route\"}", 25);
    return;
  }
  if (!ok) {
    int ec = !strcmp(error, "Unknown PID") ? 404
             : (!strncmp(error, "Reset before", 12) ||
                !strcmp(error, "Process already terminated") ||
                strstr(error, "limit reached"))
                 ? 409
                 : 400;
    char json[512];
    snprintf(json, sizeof(json), "{\"error\":\"%s\"}", error);
    respond(c, ec, "application/json", json, strlen(json));
    return;
  }
  char *out = (char *)malloc(RESPONSE_MAX);
  if (!out) {
    respond(c, 500, "application/json", "{\"error\":\"Out of memory\"}", 25);
    return;
  }
  if (!simulation_state_json(s, out, RESPONSE_MAX))
    respond(c, 500, "application/json",
            "{\"error\":\"State serialization overflow\"}", 42);
  else
    respond(c, status, "application/json", out, strlen(out));
  free(out);
}
int main(int argc, char **argv) {
  int port = 8080;
  if (argc > 1) {
    port = atoi(argv[1]);
    if (port < 1024 || port > 65535) {
      fprintf(stderr, "Port must be 1024–65535\n");
      return 1;
    }
  }
  if (argc > 2)
    snprintf(assets, sizeof(assets), "%s", argv[2]);
  Simulation sim;
  if (!simulation_init(&sim)) {
    fprintf(stderr, "Could not initialize simulation memory\n");
    return 1;
  }
  WSADATA wd;
  if (WSAStartup(MAKEWORD(2, 2), &wd)) {
    simulation_destroy(&sim);
    return 1;
  }
  SOCKET server = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (server == INVALID_SOCKET) {
    WSACleanup();
    simulation_destroy(&sim);
    return 1;
  }
  int yes = 1;
  setsockopt(server, SOL_SOCKET, SO_REUSEADDR, (const char *)&yes, sizeof(yes));
  struct sockaddr_in addr;
  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = htons((u_short)port);
  if (bind(server, (struct sockaddr *)&addr, sizeof(addr)) ||
      listen(server, 32)) {
    fprintf(stderr, "Cannot bind local port %d\n", port);
    closesocket(server);
    WSACleanup();
    simulation_destroy(&sim);
    return 1;
  }
  printf("OScope C server: http://127.0.0.1:%d\nPress Ctrl+C to stop.\n", port);
  for (;;) {
    SOCKET c = accept(server, NULL, NULL);
    if (c == INVALID_SOCKET)
      break;
    handle(c, &sim, port);
    shutdown(c, SD_SEND);
    closesocket(c);
  }
  closesocket(server);
  WSACleanup();
  simulation_destroy(&sim);
  return 0;
}
