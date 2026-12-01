#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>

static char *version = "1.2";

static size_t min, max, lower, upper;
static int enforce, words;
static size_t *wstart, *wend, wcap;     /* word boundaries for -w */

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

static void *grow(void *p, size_t n);

/* Edge punctuation stripped from a -w window: ASCII, then curly quotes in UTF-8 */
static const char *const punct[] = {
    ".", ",", "!", "?", ";", ":", "\"", "'",
    "\xe2\x80\x9c", "\xe2\x80\x9d", "\xe2\x80\x98", "\xe2\x80\x99"
};

/* Bytes of whitespace at s (n bytes left), 0 if none */
static size_t space_at(const char *s, size_t n)
{
    return n && (*s == ' ' || *s == '\t');
}

/* Bytes of punctuation or whitespace at the start (end = 0) or the end (end = 1) of s[0..n) */
static size_t edge_at(const char *s, size_t n, int end)
{
    if (n && (s[end ? n - 1 : 0] == ' ' || s[end ? n - 1 : 0] == '\t')) return 1;
    for (size_t k = 0; k < sizeof(punct) / sizeof(*punct); k++) {
        size_t l = strlen(punct[k]);
        if (l <= n && memcmp(end ? s + n - l : s, punct[k], l) == 0) return l;
    }
    return 0;
}

/* s[*a..*b) is s[0..n) without edge punctuation and whitespace */
static void strip(const char *s, size_t n, size_t *a, size_t *b)
{
    size_t l;
    for (*a = 0, *b = n; *a < *b && (l = edge_at(s + *a, *b - *a, 0)); ) *a += l;
    while (*a < *b && (l = edge_at(s + *a, *b - *a, 1))) *b -= l;
}

static size_t core_len(const char *s, size_t n)
{
    size_t a, b;
    strip(s, n, &a, &b);
    return b - a;
}

/* Write a -w window and its form without edge punctuation, each when it fits min..max */
static void word_out(const char *s, size_t n)
{
    size_t a, b;

    strip(s, n, &a, &b);
    if (n >= min && n <= max) out(s, n);
    if ((a > 0 || b < n) && b - a >= min && b - a <= max) out(s + a, b - a);
}

/* Every run of whole words of min..max bytes in s[0..len), longest first from each word */
static void word_windows(const char *s, size_t len)
{
    size_t nw = 0, i = 0, w;

    while (i < len) {
        if ((w = space_at(s + i, len - i))) { i += w; continue; }
        if (nw == wcap) {
            wcap = wcap * 2 + 64;
            wstart = grow(wstart, wcap * sizeof(*wstart));
            wend = grow(wend, wcap * sizeof(*wend));
        }
        wstart[nw] = i;
        while (i < len && !space_at(s + i, len - i)) i++;
        wend[nw++] = i;
    }
    for (size_t a = 0; a < nw; a++) {
        size_t b = a;
        if (core_len(s + wstart[a], wend[a] - wstart[a]) > max) continue;
        while (b + 1 < nw && core_len(s + wstart[a], wend[b + 1] - wstart[a]) <= max) b++;
        for (; wend[b] - wstart[a] >= min; b--) {
            word_out(s + wstart[a], wend[b] - wstart[a]);
            if (b == a) break;
        }
    }
}

/* Every window of min..max bytes in s[0..len), longest first from each start */
static void windows(const char *s, size_t len)
{
    if (enforce && len > upper) len = upper;
    if (words) {
        if (lower < len) word_windows(s + lower, len - lower);
        return;
    }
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
    fprintf(stderr, "usage: %s [-p] [-w] min max [lower] [upper]\n", prog);
    fprintf(stderr, "  -p  record mode: join each run of non-blank lines with a space, and slide over the record\n");
    fprintf(stderr, "  -w  word mode: windows start and end on words; also writes each without edge punctuation\n");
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

    while ((opt = getopt(argc, argv, "pw")) != -1) {
        if (opt == 'p') record = 1;
        else if (opt == 'w') words = 1;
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
