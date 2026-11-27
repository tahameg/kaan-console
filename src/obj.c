#include "obj.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

typedef struct { V3 *a; int n, c; } V3List;
static void push(V3List *l, V3 v) {
  if (l->n == l->c) { l->c = l->c ? l->c * 2 : 1024; l->a = realloc(l->a, sizeof(V3) * l->c); }
  l->a[l->n++] = v;
}
/* OBJ indices are 1-based; negative = relative to the end */
static int fix(long i, int n) { return i > 0 ? (int)i - 1 : i < 0 ? n + (int)i : -1; }

int obj_read(const char *path, ObjTriFn fn, void *ctx) {
  FILE *f = fopen(path, "rb");
  if (!f) return 1;
  V3List v = { 0 }, vn = { 0 };
  char line[4096], name[128] = "default";
  while (fgets(line, sizeof line, f)) {
    char *s = line;
    while (isspace((unsigned char)*s)) s++;
    if (s[0] == 'v' && s[1] == ' ') {
      V3 p = { 0, 0, 0 }; sscanf(s + 2, "%f %f %f", &p.x, &p.y, &p.z); push(&v, p);
    } else if (s[0] == 'v' && s[1] == 'n' && s[2] == ' ') {
      V3 p = { 0, 0, 1 }; sscanf(s + 3, "%f %f %f", &p.x, &p.y, &p.z); push(&vn, p);
    } else if ((s[0] == 'o' || s[0] == 'g') && s[1] == ' ') {
      sscanf(s + 2, "%127s", name);
    } else if (!strncmp(s, "usemtl ", 7)) {
      /* keep the object name, add the material: "body" + "glass" → "body.glass" */
      char m[64] = "", base[128];
      sscanf(s + 7, "%63s", m);
      char *dot = strchr(name, '.'); if (dot) *dot = 0;
      snprintf(base, sizeof base, "%s.%s", name, m);
      memcpy(name, base, sizeof name); name[sizeof name - 1] = 0;
    } else if (s[0] == 'f' && s[1] == ' ') {
      int vi[64], ni[64], k = 0;
      char *p = s + 2;
      while (*p && k < 64) {
        while (isspace((unsigned char)*p)) p++;
        if (!*p) break;
        long a = strtol(p, &p, 10), c = 0;
        if (*p == '/') {
          p++;
          if (*p != '/') strtol(p, &p, 10);            /* texture index: unused */
          if (*p == '/') { p++; c = strtol(p, &p, 10); }
        }
        while (*p && !isspace((unsigned char)*p)) p++;
        vi[k] = fix(a, v.n); ni[k] = c ? fix(c, vn.n) : -1; k++;
      }
      for (int t = 1; t + 1 < k; t++) {
        int id[3] = { 0, t, t + 1 }, ok = 1, has_n = 1;
        V3 P[3], N[3];
        for (int j = 0; j < 3; j++) {
          int a = vi[id[j]], c = ni[id[j]];
          if (a < 0 || a >= v.n) { ok = 0; break; }
          P[j] = v.a[a];
          if (c >= 0 && c < vn.n) N[j] = vn.a[c]; else { has_n = 0; N[j] = v3(0, 1, 0); }
        }
        if (ok) fn(ctx, name, P, N, has_n);
      }
    }
  }
  fclose(f);
  free(v.a); free(vn.a);
  return 0;
}
