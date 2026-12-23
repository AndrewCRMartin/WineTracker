package Charts;
# Pie charts for the Statistics and In-bond pages, drawn with D3
# (https://d3js.org) by charts.js. Each chart is printed as a card with
# its figures in a legend table, so they can be read without the chart.
# PrintChartScript() loads D3 and charts.js once, at the end of a page.
use strict;
use JSON::PP;
use Exporter qw(import);
our @EXPORT_OK = qw(QueryPairs TypeColour FoldSlices PrintPie Amount Money h
                    PrintChartScript);

# Biggest slices shown in a pie; the rest are added up as 'Other'
our $MAX_SLICES = 7;

# D3, served from this folder: version 7.9.0 (licence in d3.LICENSE)
my $D3 = 'd3.min.js';

# Runs a query that returns (label, number) rows: returns [[label, number], ...]
sub QueryPairs
{
    my ($sql, @bind) = @_;
    my $aRows = $::dbh->selectall_arrayref($sql, undef, @bind) || [];
    return [ map { [ ($_->[0] eq '' ? 'Unknown' : $_->[0]), ($_->[1] // 0) + 0 ] } @$aRows ];
}

# Each wine type is drawn in the colour of the wine (see --w-... in wine.css). A type not
# listed here gets one of the ordinary chart colours instead.
sub TypeColour
{
    my ($type) = @_;
    my %colour = (red => 'red', white => 'white', dessert => 'dessert', rose => 'rose', 'rosé' => 'rose',
                  port => 'port', sparkling => 'sparkling', champagne => 'sparkling');
    return $colour{ lc($type) =~ s/\s+//gr };
}

# Puts the rows in the given order and adds up everything after the first $MAX_SLICES as
# 'Other'. Names in the order with no row get a zero (so they still show in the legend).
# $fColour, if given, picks a fixed colour for a name (e.g. wine types); otherwise the
# slices take the chart colours 1, 2, 3 ... in order.
sub FoldSlices
{
    my ($aRows, $aOrder, $fColour) = @_;
    my %value = map { $_->[0] => $_->[1] } @$aRows;
    my @slices = map { { label => $_, value => ($value{$_} // 0), slot => 0 } } @$aOrder;
    my %listed = map { $_ => 1 } @$aOrder;
    push @slices, map { { label => $_->[0], value => $_->[1], slot => 0 } } grep { !$listed{ $_->[0] } } @$aRows;

    my $slot = 0;
    for my $s (@slices[0 .. ($#slices < $MAX_SLICES - 1 ? $#slices : $MAX_SLICES - 1)])
    {
        ++$slot;
        $s->{slot} = ($fColour && $fColour->($s->{label})) || $slot;
    }
    if (@slices > $MAX_SLICES)
    {
        my @rest  = @slices[$MAX_SLICES .. $#slices];
        my $total = 0; $total += $_->{value} for @rest;
        @slices = (@slices[0 .. $MAX_SLICES - 1],
                   { label => 'Other (' . scalar(@rest) . ')', value => $total, slot => 'other', parts => \@rest });
    }
    return \@slices;
}

# A pie chart's card: the chart (drawn by D3) and a legend table with every figure
sub PrintPie
{
    my ($id, $title, $subtitle, $aSlices, $unit, $note) = @_;
    my $total = 0; $total += $_->{value} for @$aSlices;
    my @data  = map { { label => $_->{label}, value => $_->{value}, slot => "$_->{slot}" } } @$aSlices;

    print qq{<figure class="box chart">\n},
          qq{  <figcaption><span class="k">}, h($subtitle), qq{</span><span class="v">}, h($title), qq{</span></figcaption>\n},
          qq{  <div class="pie" id="$id" data-unit="$unit" data-chart="}, h(JSON::PP->new->canonical->encode(\@data)), qq{"></div>\n},
          qq{  <table class="legend">\n};
    for my $s (@$aSlices)
    {
        my $pc = $total ? sprintf('%.0f%%', 100 * $s->{value} / $total) : '-';
        print qq{    <tr><td><i class="sw s-$s->{slot}"></i>}, h($s->{label}), qq{</td><td>}, Amount($s->{value}, $unit),
              qq{</td><td>$pc</td></tr>\n};
    }
    print qq{    <tr class="total"><td>Total</td><td>}, Amount($total, $unit), qq{</td><td></td></tr>\n},
          qq{  </table>\n};
    my ($other) = grep { $_->{parts} } @$aSlices;      # what 'Other' is made of, largest first
    if ($other)
    {
        print qq{  <details><summary>What is in &lsquo;Other&rsquo;</summary><table class="legend">\n};
        for my $p (sort { $b->{value} <=> $a->{value} || $a->{label} cmp $b->{label} } @{ $other->{parts} })
        {
            print qq{    <tr><td>}, h($p->{label}), qq{</td><td>}, Amount($p->{value}, $unit), qq{</td></tr>\n};
        }
        print qq{  </table></details>\n};
    }
    print qq{  <p class="note">}, h($note), qq{</p>\n} if $note;
    print qq{</figure>\n};
}

sub Amount
{
    my ($value, $unit) = @_;
    return Money($value) if $unit eq 'money';
    return sprintf('%d %s', $value, $value == 1 ? ($unit eq 'wines' ? 'wine' : 'bottle') : $unit);
}

sub Money
{
    my $s = sprintf('%.0f', shift);
    1 while $s =~ s/^(\d+)(\d{3})/$1,$2/;
    return "&pound;$s";
}

# Escape anything that came from the database before it goes into HTML
sub h
{
    my $s = shift // '';
    $s =~ s/&/&amp;/g;  $s =~ s/</&lt;/g;  $s =~ s/>/&gt;/g;
    $s =~ s/"/&quot;/g; $s =~ s/'/&#39;/g;
    return $s;
}

# Loads D3 and charts.js, which draws every chart on the page. $version
# is added to the address of charts.js (?v=), so that browsers fetch it
# again when it changes.
sub PrintChartScript
{
    my ($version) = @_;
    print qq{<script src="$D3"></script>\n},
          qq{<script src="charts.js?v=$version"></script>\n};
}

1;
