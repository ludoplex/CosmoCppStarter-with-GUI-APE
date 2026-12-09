/* cli.h - command line: load models / raw slices, initial selection, text report. */
#ifndef QV_CLI_H
#define QV_CLI_H
#include "gguf.h"
#include <stddef.h>

enum { QV_TAB_LAYERS, QV_TAB_MATRIX, QV_TAB_TENSORS, QV_TAB_GRID, QV_TAB_BITS, QV_TAB_SNAP, QV_TAB_COUNT };
extern const char *const qv_tab_name[QV_TAB_COUNT];

typedef struct {
  int dump;              /* print the report and exit */
  int selftest;
  const char *shot;      /* render, save framebuffer as PPM, exit */
  int width, height;
  const char *tensor;    /* initial tensor (name) */
  long block; int group; int tab;
  char filter[128];
  int include_tables;
} qv_opts;

/* Returns 0 on success; on failure prints the reason and returns 2. */
int qv_cli_parse(int argc, char **argv, qv_model *m, qv_opts *o);
void qv_cli_usage(void);
int qv_find_tensor(const qv_model *m, const char *name);   /* -1 if absent */
/* Text report of the model, plus the selected block when one is present. */
void qv_report(const qv_model *m, const qv_opts *o);
int qv_selftest(void);
/* Open from the GUI: GGUF (type empty) or raw slice (type = ggml name). */
int qv_open(qv_model *m, const char *path, const char *offset, const char *type, char *err, size_t errlen);

#endif
