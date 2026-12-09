/* cli.c - see cli.h. */
#include "cli.h"
#include "qformat.h"
#include "stats.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *const qv_tab_name[QV_TAB_COUNT] = {"layers", "matrix", "tensors", "grid", "bits", "snap"};

void qv_cli_usage(void) {
  fprintf(stderr,
    "quantviz - what an LLM's quantization actually is, layer by layer and bit by bit\n\n"
    "usage: quantviz [options] MODEL.gguf [MORE.gguf ...]\n"
    "  MODEL.gguf            GGUF file; a -00001-of-0000N name loads every shard present\n"
    "  --at OFFSET           the next GGUF starts OFFSET bytes into its file (embedded GGUF)\n"
    "  --no-split            do not expand split shards\n"
    "  --raw FILE:OFFSET:TYPE[:N[:NAME]]\n"
    "                        headerless tensor data: N weights of ggml TYPE (name or id)\n"
    "                        at byte OFFSET (0x.. allowed); N omitted = to end of file\n"
    "  --tensor NAME --block N --group G   initial selection\n"
    "  --tab layers|matrix|tensors|grid|bits|snap\n"
    "  --filter TEXT         only tensors whose name contains TEXT\n"
    "  --tables              count lookup tables (token_embd, engram) in the statistics\n"
    "  --size WxH            window size (default 1600x1000)\n"
    "  --dump                print the report to stdout instead of opening the window\n"
    "  --shot FILE.ppm       open the window, render, save it as PPM and exit\n"
    "  --selftest            check decoders and layouts against fixed vectors\n");
}

int qv_find_tensor(const qv_model *m, const char *name) {
  for (int i = 0; i < m->n_tensors; i++) if (!strcmp(m->tensors[i].name, name)) return i;
  for (int i = 0; i < m->n_tensors; i++) if (strstr(m->tensors[i].name, name)) return i;
  return -1;
}

static int load_gguf(qv_model *m, const char *path, uint64_t at, int split) {
  char err[512];
  char *sib[512]; int n = 1;
  if (split && !at) n = qv_split_siblings(path, sib, 512);
  else sib[0] = strdup(path);
  for (int i = 0; i < n; i++) {
    if (qv_model_add_gguf(m, sib[i], at, err, sizeof err)) { fprintf(stderr, "quantviz: %s\n", err); return -1; }
    free(sib[i]);
  }
  return 0;
}

static int load_raw(qv_model *m, char *spec) {
  /* FILE:OFFSET:TYPE[:N[:NAME]] - split from the right so FILE may hold ':' */
  char *f[5] = {0}; int nf = 0;
  char *s = spec;
  f[nf++] = s;
  for (char *p = s; *p && nf < 5; p++) if (*p == ':') { *p = 0; f[nf++] = p + 1; }
  if (nf < 3) { fprintf(stderr, "quantviz: --raw needs FILE:OFFSET:TYPE\n"); return -1; }
  int type = qv_type_by_name(f[2]);
  if (type < 0) { fprintf(stderr, "quantviz: unknown ggml type '%s'\n", f[2]); return -1; }
  uint64_t off = strtoull(f[1], NULL, 0), n = nf > 3 ? strtoull(f[3], NULL, 0) : 0;
  char name[512];
  if (nf > 4) snprintf(name, sizeof name, "%s", f[4]);
  else snprintf(name, sizeof name, "raw %s @%s", qv_type_name(type), f[1]);
  char err[512];
  if (qv_model_add_raw(m, f[0], off, type, n, name, err, sizeof err)) { fprintf(stderr, "quantviz: %s\n", err); return -1; }
  return 0;
}

int qv_cli_parse(int argc, char **argv, qv_model *m, qv_opts *o) {
  memset(o, 0, sizeof *o);
  o->width = 1600; o->height = 1000; o->block = 0; o->group = 0; o->tab = QV_TAB_LAYERS;
  uint64_t at = 0; int split = 1, inputs = 0;
  for (int i = 1; i < argc; i++) {
    const char *a = argv[i];
    #define NEXT() (i + 1 < argc ? argv[++i] : (fprintf(stderr, "quantviz: %s needs a value\n", a), (char *)NULL))
    if (!strcmp(a, "-h") || !strcmp(a, "--help")) { qv_cli_usage(); exit(0); }
    else if (!strcmp(a, "--at")) { char *v = NEXT(); if (!v) return 2; at = strtoull(v, NULL, 0); }
    else if (!strcmp(a, "--no-split")) split = 0;
    else if (!strcmp(a, "--raw")) { char *v = NEXT(); if (!v || load_raw(m, v)) return 2; inputs++; }
    else if (!strcmp(a, "--tensor")) { if (!(o->tensor = NEXT())) return 2; }
    else if (!strcmp(a, "--block")) { char *v = NEXT(); if (!v) return 2; o->block = atol(v); }
    else if (!strcmp(a, "--group")) { char *v = NEXT(); if (!v) return 2; o->group = atoi(v); }
    else if (!strcmp(a, "--filter")) { char *v = NEXT(); if (!v) return 2; snprintf(o->filter, sizeof o->filter, "%s", v); }
    else if (!strcmp(a, "--tables")) o->include_tables = 1;
    else if (!strcmp(a, "--dump")) o->dump = 1;
    else if (!strcmp(a, "--selftest")) o->selftest = 1;
    else if (!strcmp(a, "--shot")) { if (!(o->shot = NEXT())) return 2; }
    else if (!strcmp(a, "--size")) { char *v = NEXT(); if (!v || sscanf(v, "%dx%d", &o->width, &o->height) != 2) return 2; }
    else if (!strcmp(a, "--tab")) {
      char *v = NEXT(); if (!v) return 2;
      int k = 0; while (k < QV_TAB_COUNT && strcmp(qv_tab_name[k], v)) k++;
      if (k == QV_TAB_COUNT) { fprintf(stderr, "quantviz: unknown tab '%s'\n", v); return 2; }
      o->tab = k;
    }
    else if (a[0] == '-' && a[1]) { fprintf(stderr, "quantviz: unknown option %s\n", a); qv_cli_usage(); return 2; }
    else { if (load_gguf(m, a, at, split)) return 2; at = 0; inputs++; }
    #undef NEXT
  }
  if (!inputs && o->dump) { qv_cli_usage(); return 2; }
  return 0;
}

int qv_open(qv_model *m, const char *path, const char *offset, const char *type, char *err, size_t el) {
  uint64_t off = offset && *offset ? strtoull(offset, NULL, 0) : 0;
  if (type && *type) {
    int t = qv_type_by_name(type);
    if (t < 0) { snprintf(err, el, "unknown ggml type '%s'", type); return -1; }
    char name[512]; snprintf(name, sizeof name, "raw %s @%s", qv_type_name(t), offset && *offset ? offset : "0");
    return qv_model_add_raw(m, path, off, t, 0, name, err, el);
  }
  char *sib[512]; int n = off ? 1 : qv_split_siblings(path, sib, 512), rc = 0;
  if (off) sib[0] = strdup(path);
  for (int i = 0; i < n; i++) { if (!rc && qv_model_add_gguf(m, sib[i], off, err, el)) rc = -1; free(sib[i]); }
  return rc;
}

/* ---- report -------------------------------------------------------------- */
static void print_row(const char *label, const qv_row *r) {
  if (!r->n_tensors) return;
  printf("%-6s %9.3fB %9.2fGB  mean %.4f  median %.4f  mode %.4f  |", label, r->params / 1e9,
         r->bytes / 1e9, r->mean_bpw, r->median_bpw, r->mode_bpw);
  for (int i = 0; i < r->n_share; i++)
    printf(" %s %.2f%%", qv_type_name(r->share[i].type), 100 * r->share[i].params / r->params);
  printf("\n");
}

static void report_block(const qv_model *m, const qv_tensor *t, long blk, int grp) {
  const qv_type_info *ti = qv_type(t->type);
  if (!ti) return;
  uint8_t buf[512];
  if (qv_tensor_read(m, t, (uint64_t)blk * ti->bytes, buf, ti->bytes) != ti->bytes) {
    printf("\nblock %ld of %s: data not in the file (truncated copy?)\n", blk, t->name); return;
  }
  qv_block b;
  if (qv_decode_block(t->type, buf, &b)) { printf("\n%s: no decoder for %s\n", t->name, ti->name); return; }
  printf("\n%s  %s  block %ld  (%d weights in %d bytes, %.4f bpw)  file offset %llu\n", t->name, ti->name,
         blk, ti->blk, ti->bytes, qv_bpw(ti), (unsigned long long)(t->abs_offset + (uint64_t)blk * ti->bytes));
  printf("bytes:");
  for (int i = 0; i < ti->bytes; i++) printf("%s%02x", i % 32 ? " " : "\n  ", buf[i]);
  printf("\nd = %g, sub-scales:", b.d);
  for (int i = 0; i < b.n_sub; i++) printf(" %d", b.sub_q[i]);
  printf("\n");
  for (int k = 0; k < b.n_groups; k++) {
    const qv_group *g = &b.g[k];
    printf(" g%02d", k);
    if (g->grid_index >= 0) printf(" idx %4d", g->grid_index);
    if (g->stored_signs >= 0) printf(" signs %02x neg %02x", g->stored_signs, g->neg);
    if (g->delta) printf(" delta %+.3f", g->delta);
    printf(" scale %.6g w:", g->scale);
    for (int j = 0; j < 8; j++) printf(" %+.5f", g->w[j]);
    printf("\n");
  }
  int kind = ti->grid;
  if (kind && qv_grid(kind)->dim == 8 && grp >= 0 && grp < b.n_groups) {
    qv_cand c[5];
    int n = qv_snap8(kind, b.g[grp].w, b.g[grp].scale, c, 5);
    printf("re-snap of g%02d at its own scale (should return idx %d at distance 0):\n", grp, b.g[grp].grid_index);
    for (int i = 0; i < n; i++) printf("   #%d idx %4d dist2 %.4f delta %+.3f\n", i + 1, c[i].index, c[i].dist2, c[i].delta);
  }
}

void qv_report(const qv_model *m, const qv_opts *o) {
  printf("files: %d   tensors: %d   arch: %s   layers: %d\n", m->n_files, m->n_tensors, m->arch[0] ? m->arch : "?", m->n_layers);
  for (int i = 0; i < m->n_files; i++) {
    const qv_file *f = &m->files[i];
    printf("  [%d] %s  v%u  %llu tensors  data@%llu  %llu bytes on disk\n", i, f->path, f->version,
           (unsigned long long)f->n_tensors, (unsigned long long)f->data_start, (unsigned long long)f->size);
  }
  for (int pass = 0; pass < 2; pass++) {
    qv_stats s; qv_stats_compute(m, o->filter, pass, &s);
    printf("\n== %s (filter '%s') ==\n", pass ? "including lookup tables" : "excluding lookup tables", o->filter);
    if (!pass) {
      for (int i = 0; i < s.n_layers; i++) { char l[16]; snprintf(l, sizeof l, "L%d", i); print_row(l, &s.layers[i]); }
      print_row("other", &s.other);
    }
    print_row("TOTAL", &s.total);
    qv_stats_free(&s);
  }
  int ti = o->tensor ? qv_find_tensor(m, o->tensor) : -1;
  if (ti < 0) for (int i = 0; i < m->n_tensors && ti < 0; i++) if (m->tensors[i].present && qv_type(m->tensors[i].type) && qv_type(m->tensors[i].type)->grid) ti = i;
  if (ti >= 0) report_block(m, &m->tensors[ti], o->block, o->group);
}

/* ---- selftest ------------------------------------------------------------ */
int qv_selftest(void) {
  int bad = 0;
  qv_bit bits[2048];
  int ids[] = {16, 17, 22, 19, 29, 20, 8, 12, 13, 14};
  for (size_t k = 0; k < sizeof ids / sizeof *ids; k++) {
    const qv_type_info *ti = qv_type(ids[k]);
    int n = qv_block_layout(ids[k], bits, 2048), pad = 0, grp_bits[QV_MAX_GROUPS] = {0};
    for (int i = 0; i < n; i++) { if (bits[i].field == QV_F_PAD) pad++; if (bits[i].group >= 0) grp_bits[bits[i].group]++; }
    printf("layout %-8s %4d bits, %d unassigned, bits per group:", ti->name, n, pad);
    for (int g = 0; g < 4; g++) printf(" %d", grp_bits[g]);
    printf("\n");
    if (n != ti->bytes * 8 || pad) bad++;
  }
  /* a known IQ2_XXS block: every group must re-snap to its own index at distance 0 */
  uint8_t blk[66] = {0x00, 0x3c};   /* d = 1.0 */
  for (int ib = 0; ib < 8; ib++) {
    for (int l = 0; l < 4; l++) blk[2 + 8 * ib + l] = (uint8_t)(37 * ib + 11 * l + 5);
    uint32_t aux = ((uint32_t)(ib * 2) << 28) | ((uint32_t)(0x2a5u * (ib + 1)) & 0x0fffffff);
    memcpy(blk + 6 + 8 * ib, &aux, 4);
  }
  qv_block b; qv_decode_block(16, blk, &b);
  for (int g = 0; g < 32; g++) {
    qv_cand c; qv_snap8(QV_GRID_IQ2XXS, b.g[g].w, b.g[g].scale, &c, 1);
    if (c.index != b.g[g].grid_index || c.dist2 > 1e-6f || c.neg != b.g[g].neg) {
      printf("snap mismatch g%d: idx %d vs %d, dist %g\n", g, c.index, b.g[g].grid_index, c.dist2); bad++;
    }
  }
  printf("iq2_xxs decode/snap round trip: %s\n", bad ? "FAIL" : "ok");
  printf("selftest: %s\n", bad ? "FAIL" : "PASS");
  return bad ? 1 : 0;
}
