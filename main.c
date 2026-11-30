#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>

static char *version = "1.0";

static size_t min, max, lower, upper;
static int enforce, words;
static size_t *wstart, *wend, wcap;     /* word boundaries for -w */

static void out(const char *s, size_t n)
{
    fwrite(s, 1, n, stdout);
    putchar('\n');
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

/* Read one whole line of any length into *b. Returns its length, or (size_t)-1 at EOF */
static size_t readline(char **b, size_t *cap)
{
    size_t n = 0;
    for (;;) {
        if (*cap - n < BUFSIZ) *b = grow(*b, *cap = *cap * 2 + BUFSIZ);
        size_t room = *cap - n;
        if (room > 1 << 30) room = 1 << 30;
        if (!fgets(*b + n, (int)room, stdin)) return n ? n : (size_t)-1;
        n += strlen(*b + n);
        if (n && (*b)[n - 1] == '\n') return n;
    }
}

static int usage(const char *prog)
{
    fprintf(stderr, "CsP slider %s - Create a sliding window of text from an input list\n", version);
    fprintf(stderr, "usage: %s [-p] [-w] min max [lower] [upper]\n", prog);
    fprintf(stderr, "  -p  record mode: join each run of non-blank lines with a space, and slide over the record\n");
    fprintf(stderr, "  -w  word mode: windows start and end on words; also writes each without edge punctuation\n");
    return -1;
}

int main(int argc, char *argv[]) {

#ifdef _WINDOWS
_setmode (_fileno (stdin), _O_BINARY);
#endif // _WINDOWS

    const char *prog = argv[0];
    int record = 0, opt;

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

    if (record) {
        char *ln = NULL, *rec = NULL;
        size_t lcap = 0, rcap = 0, rlen = 0, n, a;

        while ((n = readline(&ln, &lcap)) != (size_t)-1) {
            if (n && ln[n - 1] == '\n') n--;
            if (n && ln[n - 1] == '\r') n--;
            for (a = 0; a < n && (ln[a] == ' ' || ln[a] == '\t'); a++) ;
            while (n > a && (ln[n - 1] == ' ' || ln[n - 1] == '\t')) n--;
            if (a == n) {               /* blank line ends the record */
                windows(rec, rlen);
                rlen = 0;
                continue;
            }
            if (rcap < rlen + 1 + n - a) rec = grow(rec, rcap = (rlen + 1 + n - a) * 2);
            if (rlen) rec[rlen++] = ' ';
            memcpy(rec + rlen, ln + a, n - a);
            rlen += n - a;
        }
        windows(rec, rlen);
        return 0;
    }

    char line_buf[BUFSIZ];
    char * p;
    size_t line_len = 0;

    while (fgets(line_buf, sizeof(line_buf), stdin) != NULL) {
        line_len = strlen(line_buf);

        if (line_len == 0) continue;

        p = line_buf + line_len - 1;
        if (*p == '\n') {
            *p = '\0';
            line_len--;
        }

        if ((p != line_buf) && (*--p == '\r')) {
            *p = '\0';
            line_len--;
        }

        windows(line_buf, line_len);
    }
    return 0;
}
