#!/usr/bin/perl
# One page for one wine:  wine.cgi?id=1&size=750
# "id" picks the wine; "size" picks which bottle size (a row in the skus table) to show.
use strict;
use warnings;
use utf8;
use FindBin;
use lib $FindBin::Bin;
use CGI;

my $cgi = new CGI;
print $cgi->header();

print <<__EOF;
<html>
    <head>
       <link href="detail.css" rel="stylesheet" />
    </head>
    <body>
__EOF

my $from = 2016;
my $to   = 2023;
my $vint = 2016;

# Drinking-window bar: scale runs from the vintage to 8 years after the window closes.
my $window_html = '';
if (defined $from && defined $to && defined $vint) {
    my @lt   = localtime;
    my $now  = $lt[5] + 1900 + $lt[7] / 365;
    my $end  = 2070;
    my $span = $end - $vint;
    my $pc   = sub { my $x = shift; $x = 0 if $x < 0; $x = 100 if $x > 100; sprintf '%.1f', $x };
    my $verdict = $now < $from     ? "Not ready – from $from"
                : $now > $to + 1   ? 'Past its best'
                :                    'Ready to drink';
    my ($fill_left, $fill_w, $mark) = map { $pc->($_) }
        ( ($from - $vint) / $span * 100,       # where the green fill starts
          ($to   - $from) / $span * 100,       # how wide it is
          ($now  - $vint) / $span * 100 );     # where "today" sits

    # Year labels, placed at their true positions along the bar. Most important first;
    # a label is dropped if that year is already shown (e.g. window starts in the vintage
    # year) or it would sit too close to one already placed.
    my @ticks;
    for my $yr ($from, $to, $vint, $end) {
        my $at = $pc->(($yr - $vint) / $span * 100);
        next if grep { $_->{yr} == $yr || abs($_->{at} - $at) < 9 } @ticks;
        push @ticks, { yr => $yr, at => $at };
    }
    my $ticks_html = join '', map {
        my $shift = $_->{at} < 5 ? '0' : $_->{at} > 95 ? '-100%' : '-50%';   # keep end labels inside the bar
        qq{<span style="left:$_->{at}%;transform:translateX($shift)">$_->{yr}</span>}
    } sort { $a->{at} <=> $b->{at} } @ticks;

    my @args = ($from, $to, $verdict, $fill_left, $fill_w, $mark, $ticks_html);
    $window_html = sprintf <<'HTML', @args;
<h2>Drinking window</h2>
<div class="window">
  <div class="row"><span>Drink %d - %d</span><span>%s</span></div>
  <div class="track"><div class="fill" style="left:%s%%;width:%s%%"></div><div class="mark" style="left:%s%%"></div></div>
  <div class="ticks">%s</div>
</div>
HTML
    print $window_html;
}

print "</body></html>\n";
