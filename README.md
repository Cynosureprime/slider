# slider
Create a sliding window of text from an input

## About

This tool takes an input from stdin and extracts text in a sliding window
fashion. Lengths of text will be created based on the user specified min and
max length from the input upto a new line. Optionally, the user can specify a
lower and/or upper bounded range to process the input text with.

If the input was "sometexthere" and the min-len specified was 8 and the max-len
specified was 10 then the following strings would be created:
```
sometexthe
sometexth
sometext
ometexther
ometexthe
ometexth
...
```

This tool can be used to blindly extract phrases from various inputs,
alternatively it can be used to parse data dumps in a brute-force manner
without having to understand the data format as it would remove all tags and
formatting associated with the input.
## Usage
`stdin | slider [-p] [-w] min max [lower] [upper]`

`-p` record mode: a record is a run of non-blank lines, ended by a blank line
or by the end of the input. The lines of a record are trimmed of spaces and
tabs at both ends and joined with one space, and the windows are made over the
joined record, so a phrase wrapped across lines is still found. `lower` and
`upper` then apply to the record. Use it for subtitles (.srt), screenplays,
e-mail and other text wrapped for the screen or page. Do not use it for input
with no blank lines, such as a chat log or a word list: the whole input becomes
one record. A record can be of any length; it is never truncated.

`-w` word mode: a window starts and ends on a word boundary, where a word is a
run of characters that are not a space or a tab. `min` and `max` still count
bytes, including the spaces inside the window. Each window is also written
without its leading and trailing punctuation (`.,!?;:"'` and curly quotes),
when that form differs; each form is written only when its length is within
`min` to `max`. A word longer than `max` makes no window. Word mode makes far
fewer candidates than byte windows, but finds only phrases that begin and end
on a word: use byte windows for passwords cut from inside words.

`lower` and `upper` are 1-based byte positions. `lower` without `upper`
means no upper limit.

Lines can be of any length, and are never cut. A NUL byte is data like any
other byte, so a data dump can be read as it is.

## Examples
Linux:
`cat inputfile.txt | slider 8 12 > output.txt`\
Windows:
`type inputfile.txt | slider 8 12 > output.txt`

The above will slide along the input and create strings of lengths 8 to 12,
writing them to an output file. 

`echo somethingwashere | slider 8 12 2 15`

The above will slide along the text string "somethingwashere" starting at
position 2 up to position 15 and create sub strings of lengths 8 to 12.
```
omethingwash
omethingwas
omethingwa
...
```

`slider -p 8 20 < film.srt > output.txt`

The above joins each subtitle cue into one record, so a sentence wrapped over
two subtitle lines makes windows that cross the line break.

`echo 'Did anyone see the lights?' | slider -w 8 14`

```
Did anyone see
Did anyone
anyone see the
anyone see
see the lights
the lights?
the lights
```

`see the lights?` is 15 bytes, so only its 14-byte form without the `?` is
written.
