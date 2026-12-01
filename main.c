#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>

static char *version = "1.1";

static size_t min, max, lower, upper;
static int enforce;

static char obuf[1 << 16];     /* output, written in blocks */
static size_t olen;

static void flush_out(void)
{
    fwrite(obuf, 1, olen, stdout);
    olen = 0;
}

static void out(const char *s, size_t n)
{
    if (olen + n + 1 > sizeof(obuf)) {
        flush_out();
        if (n + 1 > sizeof(obuf)) {
            fwrite(s, 1, n, stdout);
            putchar('\n');
            return;
        }
    }
    memcpy(obuf + olen, s, n);
    olen += n;
    obuf[olen++] = '\n';
}

/* Every window of min..max bytes in s[0..len), longest first from each start */
static void windows(const char *s, size_t len)
{
    if (enforce && len > upper) len = upper;
    for (size_t pos = lower; pos < len && len - pos >= min; pos++) {
        size_t end = len - pos;
        if (end > max) end = max;
        for (size_t cur = end; cur >= min; cur--) out(s + pos, cur);
    }
}

static void *grow(void *p, size_t n)
{
    if (!(p = realloc(p, n))) {
        fprintf(stderr, "Error, out of memory for a %zu-byte record\n", n);
        exit(1);
    }
    return p;
}

static char ibuf[1 << 16];     /* input, read in blocks */
static size_t ipos, ilen;

/* Read one line of any length into *b, without its end (\n or a NUL byte) or a \r before it.
   Returns its length, or (size_t)-1 at EOF */
static size_t readline(char **b, size_t *cap)
{
    size_t n = 0;
    int got = 0;

    for (;;) {
        if (ipos == ilen) {
            ipos = 0;
            if (!(ilen = fread(ibuf, 1, sizeof(ibuf), stdin))) {
                if (ferror(stdin)) {
                    fprintf(stderr, "Error reading input\n");
                    exit(1);
                }
                break;
            }
        }
        got = 1;
        char *nl = memchr(ibuf + ipos, '\n', ilen - ipos);
        char *z = memchr(ibuf + ipos, '\0', (nl ? (size_t)(nl - ibuf) : ilen) - ipos);
        if (z) nl = z;              /* a NUL byte is read as a line break */
        size_t k = (nl ? (size_t)(nl - ibuf) : ilen) - ipos;
        if (*cap < n + k + 1) *b = grow(*b, *cap = (n + k + 1) * 2);
        memcpy(*b + n, ibuf + ipos, k);
        n += k;
        ipos += k;
        if (nl) {
            ipos++;
            break;
        }
    }
    if (!got) return (size_t)-1;
    if (n && (*b)[n - 1] == '\r') n--;
    (*b)[n] = '\0';
    return n;
}

static int record;             /* -p */
static char *rec;              /* the record being joined */
static size_t rcap, rlen;

/* One input line: its windows, or (-p) part of the record, where a blank line ends the record */
static void line(const char *s, size_t n)
{
    size_t a;

    if (!record) {
        windows(s, n);
        return;
    }
    for (a = 0; a < n && (s[a] == ' ' || s[a] == '\t'); a++) ;
    while (n > a && (s[n - 1] == ' ' || s[n - 1] == '\t')) n--;
    if (a == n) {
        windows(rec, rlen);
        rlen = 0;
        return;
    }
    if (rcap < rlen + 1 + n - a) rec = grow(rec, rcap = (rlen + 1 + n - a) * 2);
    if (rlen) rec[rlen++] = ' ';
    memcpy(rec + rlen, s + a, n - a);
    rlen += n - a;
}

static int usage(const char *prog)
{
    fprintf(stderr, "CsP slider %s - Create a sliding window of text from an input list\n", version);
    fprintf(stderr, "usage: %s [-p] min max [lower] [upper]\n", prog);
    fprintf(stderr, "  -p  record mode: join each run of non-blank lines with a space, and slide over the record\n");
    fprintf(stderr, "  lower and upper are 1-based byte positions; lower alone means no upper limit\n");
    fprintf(stderr, "  A NUL byte is read as a line break\n");
    return -1;
}

int main(int argc, char *argv[]) {

#ifdef _WINDOWS
_setmode (_fileno (stdin), _O_BINARY);
#endif // _WINDOWS

    const char *prog = argv[0];
    int opt;

    while ((opt = getopt(argc, argv, "p")) != -1) {
        if (opt == 'p') record = 1;
        else return usage(prog);
    }
    argc -= optind;
    argv += optind;

    if (argc < 2 || argc > 4) return usage(prog);

    min = strtoul(argv[0], NULL, 10);
    max = strtoul(argv[1], NULL, 10);

    if (min < 1) {
        fprintf(stderr, "Error, min cannot be smaller than 1\n");
        return -1;
    }

    if (min > max) {
        fprintf(stderr, "Error, max cannot be smaller than min\n");
        return -1;
    }

    if (argc > 2) {
        lower = strtoul(argv[2], NULL, 10);
        upper = argc > 3 ? strtoul(argv[3], NULL, 10) : 0;

        if (lower < 1) {
            fprintf(stderr, "Error, lower cannot be smaller than 1\n");
            return -1;
        }

        if (lower < upper) {
            enforce = 1;
        }

        lower--;
    }

    char *ln = NULL;
    size_t lcap = 0, n;

    while ((n = readline(&ln, &lcap)) != (size_t)-1) line(ln, n);
    if (record) windows(rec, rlen);
    flush_out();
    if (fflush(stdout) || ferror(stdout)) {
        perror("Error writing output");
        return 1;
    }
    return 0;
}
