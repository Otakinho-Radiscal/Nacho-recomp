// lzxdec <in.lzx> <out.bin> <out_size> <window_size>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mspack.h"
#include "lzx.h"
struct mf { struct mspack_system *s; FILE *f; };
static struct mspack_file *o(struct mspack_system *s, const char *fn, int m){ struct mf *h=malloc(sizeof *h); h->f=fopen(fn, m==MSPACK_SYS_OPEN_READ?"rb":"wb"); if(!h->f){free(h);return NULL;} return (struct mspack_file*)h; }
static void c(struct mspack_file *f){ fclose(((struct mf*)f)->f); free(f); }
static int r(struct mspack_file *f, void *b, int n){ return (int)fread(b,1,n,((struct mf*)f)->f); }
static int w(struct mspack_file *f, void *b, int n){ return (int)fwrite(b,1,n,((struct mf*)f)->f); }
static int sk(struct mspack_file *f, off_t o, int m){ return fseeko(((struct mf*)f)->f,o,m==MSPACK_SYS_SEEK_START?SEEK_SET:m==MSPACK_SYS_SEEK_CUR?SEEK_CUR:SEEK_END); }
static off_t t(struct mspack_file *f){ return ftello(((struct mf*)f)->f); }
static void msg(struct mspack_file *f, const char *fmt, ...){ }
static void *al(struct mspack_system *s, size_t n){ return calloc(n,1); }
static void fr(void *p){ free(p); }
static void cp(void *s, void *d, size_t n){ memcpy(d,s,n); }
int main(int argc, char **argv){
  struct mspack_system sys = { o,c,r,w,sk,t,msg,al,fr,cp,NULL };
  off_t out_size = strtoll(argv[3],0,0); int wsz = strtol(argv[4],0,0); int bits=0; while((1<<bits)<wsz) bits++;
  struct mspack_file *in = o(&sys, argv[1], MSPACK_SYS_OPEN_READ), *out = o(&sys, argv[2], MSPACK_SYS_OPEN_WRITE);
  struct lzxd_stream *z = lzxd_init(&sys, in, out, bits, 0, 0x8000, out_size, 0);
  int rc = lzxd_decompress(z, out_size); lzxd_free(z); c(in); c(out);
  printf("lzxd rc=%d\n", rc); return rc;
}
