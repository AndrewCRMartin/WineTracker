#!/usr/bin/perl
# The shop page: six big filter tiles + the list of matching wines.
# Every click is an ordinary link (?region=France&price=2&open=status), so the page
# works without JavaScript and every filtered view can be bookmarked.
use strict;
use warnings;
use utf8;
use FindBin;
use lib $FindBin::Bin;
use CGI;
use URI::Escape qw(uri_escape_utf8);
use WineShop qw(dbh h money page_start page_end %SIZE_LABEL %STATUS_LABEL);

my $q    = CGI->new;
my $db   = dbh();
my $year = (localtime)[5] + 1900;

# ---- 1. Filter definitions ---------------------------------------------------
# The SQL for each band is written HERE, never built from user input.
# Format: [ label, SQL condition, @bind_values ]
my $PRICE = 'COALESCE(s.discount_price_pence, s.price_pence)';
my %BANDS = (
    price => [
        ['Under £15',    "$PRICE < 1500"],
        ['£15–£30',      "$PRICE BETWEEN 1500 AND 2999"],
        ['£30–£60',      "$PRICE BETWEEN 3000 AND 5999"],
        ['£60 and over', "$PRICE >= 6000"],
    ],
    drink => [
        ['Drink now',       'w.drink_from <= ? AND w.drink_to >= ?', $year, $year],
        ['Within 3 years',  'w.drink_from > ? AND w.drink_from <= ?', $year, $year + 3],
        ['Cellar 3+ years', 'w.drink_from > ?', $year + 3],
    ],
    vintage => [
        ['2022 or newer', 'w.vintage >= 2022'],
        ['2018–2021',     'w.vintage BETWEEN 2018 AND 2021'],
        ['2010–2017',     'w.vintage BETWEEN 2010 AND 2017'],
        ['Before 2010',   'w.vintage < 2010'],
    ],
);

# The options shown in each tile's panel: [ value-for-the-URL, label ]
my %OPTIONS = (
    region => [ map { [$_, $_] }
                @{ $db->selectcol_arrayref('SELECT DISTINCT country FROM regions ORDER BY country') } ],
    status => [ map { [$_, $STATUS_LABEL{$_}] } qw(retail in_bond arriving) ],
    size   => [ map { [$_, $SIZE_LABEL{$_}] } sort { $a <=> $b } keys %SIZE_LABEL ],
);
for my $k (keys %BANDS) {
    $OPTIONS{$k} = [ map { [$_, $BANDS{$k}[$_][0]] } 0 .. $#{ $BANDS{$k} } ];
}

# [ key, title, "any" text, CSS class, bottle symbol ]
my @TILES = (
    [region  => 'Region',          'Any region',  't-region',  'bx'],
    [price   => 'Price',           'Any price',   't-price',   'sp'],
    [status  => 'Status',          'Any status',  't-status',  'hk'],
    [size    => 'Bottle size',     'Any size',    't-size',    undef],   # three bottles
    [drink   => 'Drinking window', 'Any window',  't-drink',   'bg'],
    [vintage => 'Vintage',         'Any vintage', 't-vintage', 'vt'],
);

# ---- 2. Read and validate the URL parameters ------------------------------------
# A value is only accepted if it is one of the options we offered. Anything else is ignored.
my %f;
for my $k (keys %OPTIONS) {
    my $v = $q->param($k);
    next unless defined $v;
    $f{$k} = $v if grep { $_->[0] eq $v } @{ $OPTIONS{$k} };
}
my $open = $q->param('open');
$open = undef unless defined $open && exists $OPTIONS{$open};

# ---- 3. Build the SQL query ------------------------------------------------------
# Only fixed SQL text goes into the query; user-supplied values travel as ? placeholders.
my (@where, @bind);
if (defined $f{region}) { push @where, 'r.country = ?';        push @bind, $f{region}; }
if (defined $f{status}) { push @where, 's.status = ?';         push @bind, $f{status}; }
if (defined $f{size})   { push @where, 's.bottle_size_ml = ?'; push @bind, $f{size};   }
for my $k (qw(price drink vintage)) {
    next unless defined $f{$k};
    my (undef, $cond, @b) = @{ $BANDS{$k}[ $f{$k} ] };
    push @where, $cond;
    push @bind,  @b;
}

my $sql = q{
    SELECT w.id, w.name, w.vintage, r.country, r.region, r.subregion,
           s.bottle_size_ml, s.price_pence, s.discount_price_pence, s.status, s.stock
    FROM skus s
    JOIN wines   w ON w.id = s.wine_id
    JOIN regions r ON r.id = w.region_id
};
$sql .= ' WHERE ' . join(' AND ', @where) if @where;
$sql .= ' ORDER BY w.name, s.bottle_size_ml';
my $rows = $db->selectall_arrayref($sql, { Slice => {} }, @bind);

# ---- 4. Helper: a link that keeps the current filters but changes some -------
my $link_to = sub {
    my %change = @_;                       # key => value, or key => undef to remove
    my %p = (%f, (defined $open ? (open => $open) : ()), %change);
    my @kv = map { uri_escape_utf8($_) . '=' . uri_escape_utf8($p{$_}) }
             grep { defined $p{$_} } sort keys %p;
    return 'index.cgi' . (@kv ? '?' . join('&amp;', @kv) : '');
};

# ---- 5. Draw the page ---------------------------------------------------------------
page_start('Vine & Cellar – Wine Shop', 'shop.css');
print <<'HTML';
<div class="wrap">
<header>
  <h1>Vine &amp; Cellar</h1>
  <p>Independent wine merchants since 1994. Choose how you’d like to browse our shelves.</p>
</header>
<div class="tiles" role="group" aria-label="Browse wines by">
HTML

my $trio = '<span class="trio" aria-hidden="true">'
         . join('', map { qq{<svg class="$_"><use href="#bx"/></svg>} } qw(s1 s2 s3))
         . '</span>';

for my $t (@TILES) {
    my ($k, $title, $any, $cls, $sym) = @$t;
    my ($chosen) = defined $f{$k} ? grep({ $_->[0] eq $f{$k} } @{ $OPTIONS{$k} }) : ();
    my $value    = $chosen ? $chosen->[1] : $any;
    my $is_open  = defined $open && $open eq $k;
    my $href     = $link_to->(open => $is_open ? undef : $k);
    my $art      = defined $sym ? qq{<svg class="bot" aria-hidden="true"><use href="#$sym"/></svg>} : $trio;
    print qq{  <a class="tile $cls}, ($is_open ? ' open' : ''), qq{" href="$href">}
        , '<span class="t">', h($title), '</span><span class="v">', h($value), "</span>$art</a>\n";
}
print "</div>\n";

# The options panel for whichever tile is open
if ($open) {
    my ($title) = map { $_->[1] } grep { $_->[0] eq $open } @TILES;
    print qq{<section id="panel" aria-live="polite"><h2>Choose: }, h($title), qq{</h2><div class="chips">\n};
    print '  <a class="chip" href="', $link_to->($open => undef), '"',
          (defined $f{$open} ? '' : ' aria-current="true"'), ">Any</a>\n";
    for my $o (@{ $OPTIONS{$open} }) {
        my ($val, $label) = @$o;
        print '  <a class="chip" href="', $link_to->($open => $val), '"',
              ((defined $f{$open} && $f{$open} eq $val) ? ' aria-current="true"' : ''),
              '>', h($label), "</a>\n";
    }
    print "</div></section>\n";
}

# The results
my $n = @$rows;
print qq{<div class="bar"><h2>$n }, ($n == 1 ? 'wine' : 'wines'),
      qq{</h2><a class="reset" href="index.cgi">Clear all filters</a></div>\n<div class="list">\n};

print qq{<div class="empty">No wines match these filters. Clear a filter to see more.</div>\n} unless $n;

for my $r (@$rows) {
    my $price  = $r->{discount_price_pence} // $r->{price_pence};
    my $place  = join ', ', grep { defined } @{$r}{qw(subregion region country)};
    my $status = $r->{stock} == 0 && $r->{status} ne 'arriving' ? 'Sold out'
               : $STATUS_LABEL{ $r->{status} };
    my $name   = join ' ', grep { defined } @{$r}{qw(name vintage)};
    print '<a class="wine" href="wine.cgi?id=', $r->{id}, '&amp;size=', $r->{bottle_size_ml}, '">',
          '<b>', h($name), '</b>',
          '<span class="price">', money($price), '</span>',
          '<span class="meta">', h($place), ' · ', h($SIZE_LABEL{ $r->{bottle_size_ml} } // "$r->{bottle_size_ml} ml"),
          '<span class="badge">', h($status), "</span></span></a>\n";
}

print "</div>\n</div>\n";
page_end();
