#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>

static char *version = "1.0";

static size_t min, max, lower, upper;
static int enforce;

static void out(const char *s, size_t n)
{
    fwrite(s, 1, n, stdout);
    putchar('\n');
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
    fprintf(stderr, "usage: %s [-p] min max [lower] [upper]\n", prog);
    fprintf(stderr, "  -p  record mode: join each run of non-blank lines with a space, and slide over the record\n");
    return -1;
}

int main(int argc, char *argv[]) {

#ifdef _WINDOWS
_setmode (_fileno (stdin), _O_BINARY);
#endif // _WINDOWS

    const char *prog = argv[0];
    int record = 0, opt;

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
