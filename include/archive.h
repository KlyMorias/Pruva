#pragma once
#include "zip.h"
/* Caller owns the catalog. Operations never retain fs_data pointers. */
const char *archive_open(int id,ZipIndex *catalog);
const char *archive_create(int destination,const int *ids,int count,int *saved);
/* member == -1 checks/extracts the entire archive. On success, output
 * receives the ID of a newly created folder, unless verify_only is set. */
const char *archive_extract(int id,u32 revision,int member,bool verify_only,int *output);
