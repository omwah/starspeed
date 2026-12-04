#!/usr/bin/perl
# Prints "file:line: text" for every floating literal (0.5, .5, 1e3, 2.f, 3.0f) in the files named on the command line.
# Comments, string literals and character literals are left out; integer literals, hexadecimal numbers, digit
# separators (1'000) and member access after an index (a[0].x) are not floating literals. Used by tools/lint.sh.
use strict;
use warnings;

for my $file (@ARGV) {
    open(my $in, '<', $file) or next;
    my $block = 0;
    while (my $line = <$in>) {
        my $l = $line;
        $l =~ s{"(?:[^"\\]|\\.)*"}{""}g;
        $l =~ s{'(?:[^'\\]|\\.)'}{''}g;
        $l =~ s{/\*.*?\*/}{}g;
        $l =~ s{//.*}{};
        if ($block) {
            if ($l =~ s{^.*?\*/}{}) { $block = 0 } else { next }
        }
        $block = 1 if $l =~ s{/\*.*}{};
        if ($l =~ /(?<![\w.])(?:\d+\.\d*|\.\d+|\d+(?=[eE][+-]?\d))(?:[eE][+-]?\d+)?[fFlL]?(?![\w.])/) {
            print "$file:$.: $line";
        }
    }
    close($in);
}
exit 0;
