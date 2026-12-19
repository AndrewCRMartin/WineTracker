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
use POSIX qw(floor ceil);
use WineShop qw(dbh h money page_start page_end %SIZE_LABEL %STATUS_LABEL $LOW_STOCK);
use StateButton qw(state_button state_button_valid);
use PullDown qw(pull_down pull_down_valid pull_down_options_from_db);
use Auth qw(logged_in login_button);
use DrinkState qw(drink_state_control drink_state_condition drink_state_valid);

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

# Drinking readiness (not-ready / ready / drink-up); anything else is ignored.
my $ready = $q->param('readiness');
$ready = undef unless drink_state_valid($ready);

# Stock level: a second use of the same state button (sold out / low stock / plenty).
my @STOCK_STATES = (
    ['sold-out', 'Sold out',  'No bottles left', 'red'  ],
    ['low',      'Low stock', 'Just a few left', 'gold' ],
    ['plenty',   'Plenty',    'Well stocked',    'green'],
);
my %STOCK_SQL = (                      # fixed SQL for each state: [ condition, @bind_values ]
    'sold-out' => ["s.stock = 0 AND s.status <> 'arriving'"],
    'low'      => ['s.stock BETWEEN 1 AND ?', $LOW_STOCK],
    'plenty'   => ['s.stock > ?',             $LOW_STOCK],
);
my $stock = $q->param('stock');
$stock = undef unless state_button_valid(\@STOCK_STATES, $stock);

# Pull-downs (PullDown.pm): wine type, style, and region grouped under its country.
# The options come straight from the database, so a new type, style or region appears by
# itself as soon as a wine that uses it is added. (See PullDown.pm for the settings.)
# The ORDER BY decides the order of each list. The CASE / sort columns are not shown anywhere.
my %TYPE_LABEL = (rose => 'Rosé');                       # only the ones that need special spelling
my @TYPE_OPTS  = pull_down_options_from_db($db, q{
        SELECT wine_type AS value, wine_type AS label
        FROM wines GROUP BY wine_type
        ORDER BY CASE wine_type WHEN 'red' THEN 1 WHEN 'white' THEN 2 WHEN 'rose' THEN 3
                                WHEN 'sparkling' THEN 4 WHEN 'sweet' THEN 5 ELSE 6 END, wine_type},
    label => sub { $TYPE_LABEL{ $_[0] } // ucfirst $_[0] });
my @STYLE_OPTS = pull_down_options_from_db($db, q{
        SELECT style AS value, style AS label
        FROM wines GROUP BY style
        ORDER BY CASE style WHEN 'easy-drinking' THEN 1 WHEN 'serious' THEN 2 ELSE 3 END, style},
    label => sub { ucfirst $_[0] });
my @AREA_OPTS  = pull_down_options_from_db($db, q{
        SELECT r.country AS "group", r.id AS value, r.region AS label, COUNT(w.id) AS caption
        FROM regions r JOIN wines w ON w.region_id = r.id
        GROUP BY r.id, r.country, r.region ORDER BY r.country, r.region},
    group => 1,
    note  => sub { $_[0] == 1 ? '1 wine' : "$_[0] wines" });
my %PD     = (type => \@TYPE_OPTS, style => \@STYLE_OPTS, area => \@AREA_OPTS);
my %PD_SQL = (type => 'w.wine_type = ?', style => 'w.style = ?', area => 'w.region_id = ?');
my %pd;                                  # the pull-down values that were chosen (and are valid)
for my $k (keys %PD) {
    my $v = $q->param($k);
    $pd{$k} = $v if pull_down_valid($PD{$k}, $v);
}

# ---- 2b. Range sliders (vintage years, drinking-window years, price in whole pounds) ----
# The slider ends come from the data itself, so they always match what is on the shelves.
my %BOUNDS;
@{ $BOUNDS{vintage} } = $db->selectrow_array('SELECT MIN(vintage), MAX(vintage) FROM wines');
@{ $BOUNDS{drink}   } = $db->selectrow_array('SELECT MIN(drink_from), MAX(drink_to) FROM wines');
{
    my ($lo, $hi) = $db->selectrow_array("SELECT MIN($PRICE), MAX($PRICE) FROM skus s");
    @{ $BOUNDS{price} } = defined $lo ? (5 * floor($lo / 500), 5 * ceil($hi / 500)) : (undef, undef);
}

my %range;     # key => [from, to]; only set when the slider is narrower than its full width
for my $k (keys %BOUNDS) {
    my ($b_lo, $b_hi) = @{ $BOUNDS{$k} };
    next unless defined $b_lo && defined $b_hi;
    my ($lo, $hi) = map {
        my $v = $q->param("${k}_$_");
        defined $v && $v =~ /^\d{1,6}$/ ? $v + 0 : undef;       # whole numbers only
    } qw(from to);
    $lo = $b_lo unless defined $lo;   $hi = $b_hi unless defined $hi;
    $lo = $b_lo if $lo < $b_lo;       $hi = $b_hi if $hi > $b_hi;
    $lo = $b_hi if $lo > $b_hi;       $hi = $b_lo if $hi < $b_lo;
    ($lo, $hi) = ($hi, $lo) if $lo > $hi;
    $range{$k} = [$lo, $hi] if $lo > $b_lo || $hi < $b_hi;
}
my %rparams = map { ("$_\_from" => $range{$_}[0], "$_\_to" => $range{$_}[1]) } keys %range;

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

if (defined $ready) {
    my ($cond, @b) = drink_state_condition($ready, $year);
    push @where, $cond;
    push @bind,  @b;
}

if (defined $stock) {
    my ($cond, @b) = @{ $STOCK_SQL{$stock} };
    push @where, $cond;
    push @bind,  @b;
}

for my $k (sort keys %pd) {
    push @where, $PD_SQL{$k};
    push @bind,  $pd{$k};
}

# Sliders. Vintage: wines made in the range. Drinking window: wines that are drinkable
# at some point inside the range (their window overlaps it). Price: what you would pay (the discount price if any).
if (my $r = $range{vintage}) { push @where, 'w.vintage BETWEEN ? AND ?';            push @bind, @$r; }
if (my $r = $range{drink})   { push @where, 'w.drink_from <= ? AND w.drink_to >= ?'; push @bind, $r->[1], $r->[0]; }
if (my $r = $range{price})   { push @where, "$PRICE BETWEEN ? AND ?";               push @bind, $r->[0] * 100, $r->[1] * 100 + 99; }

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
    my %p = (%f, %rparams, (defined $ready ? (readiness => $ready) : ()), (defined $stock ? (stock => $stock) : ()), %pd,
             (defined $open ? (open => $open) : ()), %change);
    my @kv = map { uri_escape_utf8($_) . '=' . uri_escape_utf8($p{$_}) }
             grep { defined $p{$_} } sort keys %p;
    return 'index.cgi' . (@kv ? '?' . join('&amp;', @kv) : '');
};

# ---- 5. Draw the page ---------------------------------------------------------------
# Who is logged in? (Auth.pm reads the login cookie.) The Login button goes above the browse buttons.
my $me          = logged_in();
my $login_state = ($q->param('login') // '') =~ /^(failed|required)$/ ? $1 : '';
my $here        = ($ENV{REQUEST_URI} // 'index.cgi') =~ s/([?&])login=[A-Za-z]*&?/$1/gr =~ s/[?&]$//r;

page_start('Vine & Cellar – Wine Shop', ['shop.css', 'statebutton.css', 'pulldown.css', 'login.css']);
print <<'HTML';
<div class="wrap">
<header>
  <h1>Vine &amp; Cellar</h1>
  <p>Independent wine merchants since 1994. Choose how you’d like to browse our shelves.</p>
</header>
HTML
login_button(user => $me, status => $login_state, return => $here);
print <<'HTML';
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

# The range sliders: a plain GET form, so it works without JavaScript (the script at the
# bottom only adds the two-handle look). The tile filters ride along as hidden fields.
my @SLIDERS = (   # key, heading, prefix, step
    [vintage => 'Vintage year',    '',  1],
    [drink   => 'Drinking window', '',  1],
    [price   => 'Price',           '£', 1],
);
if (my @active = grep { defined $BOUNDS{ $_->[0] }[0] } @SLIDERS) {
    print qq{<form class="fine" method="get" action="index.cgi">\n<h2>Fine-tune your search</h2>\n},
          qq{<p class="hint">Drag the handles to set a range. Drinking window finds wines that are ready to drink at some point in the years you choose.</p>\n};
    print '<input type="hidden" name="', h($_), '" value="', h($f{$_}), qq{">\n} for sort keys %f;
    print '<input type="hidden" name="open" value="', h($open), qq{">\n} if defined $open;
    print qq{<div class="sliders">\n};
    for my $s (@active) {
        my ($k, $title, $pre, $step) = @$s;
        my ($lo, $hi)   = @{ $BOUNDS{$k} };
        my ($vlo, $vhi) = $range{$k} ? @{ $range{$k} } : ($lo, $hi);
        print <<"HTML";
<div class="dual" data-prefix="$pre">
  <div class="dual-head"><label for="${k}_from">$title</label><output>$pre$vlo – $pre$vhi</output></div>
  <div class="dual-body"><div class="dual-fill"></div>
    <input type="range" id="${k}_from" name="${k}_from" min="$lo" max="$hi" step="$step" value="$vlo" aria-label="$title, from">
    <input type="range" id="${k}_to" name="${k}_to" min="$lo" max="$hi" step="$step" value="$vhi" aria-label="$title, to">
  </div>
  <div class="dual-ends"><span>$pre$lo</span><span>$pre$hi</span></div>
</div>
HTML
    }
    print qq{</div>\n};
    drink_state_control(selected => $ready, position => 'first');          # 3-state button: readiness (DrinkState.pm)
    state_button(                                     # 3-state button: stock level (StateButton.pm)
        name     => 'stock',
        label    => 'Stock level',
        neutral  => ['Any stock level', 'Any wine'],
        states   => \@STOCK_STATES,
        selected => $stock,
        pips     => 0,
        position => 'last',
    );
    pull_down(name => 'type',  label => 'Wine type',   neutral => 'Any type',   options => \@TYPE_OPTS,
              selected => $pd{type},  colour => 'rose',  position => 'first');
    pull_down(name => 'style', label => 'Style',       neutral => 'Any style',  options => \@STYLE_OPTS,
              selected => $pd{style}, colour => 'tawny', position => 'middle');
    pull_down(name => 'area',  label => 'Wine region', neutral => 'Any region', options => \@AREA_OPTS,
              selected => $pd{area},  colour => 'gold',  position => 'last');
    print qq{<div class="fine-actions"><button class="apply" type="submit">Show matching wines</button>},
          qq{<a class="reset" href="index.cgi">Clear all filters</a></div>\n</form>\n};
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

# Turns each pair of sliders into one two-handle slider and keeps the label up to date.
print <<'JS';
<script>
document.documentElement.classList.add('js');
document.querySelectorAll('.dual').forEach(function (d) {
  var a = d.querySelectorAll('input')[0], b = d.querySelectorAll('input')[1];
  var out = d.querySelector('output'), fill = d.querySelector('.dual-fill'), pre = d.dataset.prefix || '';
  var min = +a.min, max = +a.max;
  function update(src) {
    if (+a.value > +b.value) { if (src === a) a.value = b.value; else b.value = a.value; }
    var f1 = (a.value - min) / (max - min), f2 = (b.value - min) / (max - min);
    fill.style.left = 'calc(14px + (100% - 28px) * ' + f1 + ')';
    fill.style.width = 'calc((100% - 28px) * ' + (f2 - f1) + ')';
    out.textContent = pre + a.value + ' \u2013 ' + pre + b.value;
    a.style.zIndex = f1 > 0.5 ? 3 : 1;   // so the left handle is still reachable when both sit at the right end
    b.style.zIndex = 2;
  }
  a.addEventListener('input', function () { update(a); });
  b.addEventListener('input', function () { update(b); });
  update();
});
</script>
JS
page_end();
