#ifndef OSCOPE_FILESYSTEM_H
#define OSCOPE_FILESYSTEM_H
#include <stddef.h>
#define FS_CAPACITY (1024u*1024u)
#define FS_NODE_LIMIT 512
#define FS_CONTENT_LIMIT 4096
typedef struct FsNode { char name[65]; int directory; size_t size; unsigned modified; char *content; struct FsNode *parent,*children,*next; } FsNode;
typedef struct { FsNode *root; size_t used,nodes; unsigned sequence; } FileSystem;
int fs_init(FileSystem *fs);
void fs_destroy(FileSystem *fs);
FsNode *fs_resolve(FileSystem *fs,const char *path);
int fs_create(FileSystem *fs,const char *path,const char *name,int directory,char *error,size_t cap);
int fs_save(FileSystem *fs,const char *path,const char *name,const char *content,char *error,size_t cap);
int fs_rename(FileSystem *fs,const char *path,const char *name,const char *new_name,char *error,size_t cap);
int fs_delete(FileSystem *fs,const char *path,const char *name,char *error,size_t cap);
int fs_list_json(const FileSystem *fs,const char *path,char *out,size_t cap);
int fs_search_json(const FileSystem *fs,const char *query,char *out,size_t cap);
#endif
