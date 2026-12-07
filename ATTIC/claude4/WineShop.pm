package WineShop;
# Shared helpers for the Vine & Cellar CGI scripts.
use strict;
use warnings;
use utf8;
use FindBin;
use DBI;
use Exporter 'import';

our @EXPORT_OK = qw(dbh h money fmt_date fmt_month page_start page_end
                    %SIZE_LABEL %SIZE_SHORT %STATUS_LABEL %SYMBOL $LOW_STOCK);

# ---- configuration ---------------------------------------------------------
# For MySQL use e.g.  "dbi:mysql:database=wineshop;mysql_enable_utf8mb4=1", $user, $pass
our $DSN       = $ENV{WINE_DSN} // 'dbi:SQLite:dbname=' . ($ENV{WINE_DB} // '/var/www/wine/wines.db');
our $DB_USER   = $ENV{WINE_DB_USER} // '';
our $DB_PASS   = $ENV{WINE_DB_PASS} // '';
our $LOW_STOCK = 6;    # this many bottles or fewer = "low stock"

our %SIZE_LABEL   = (375 => 'Half (375 ml)', 750 => 'Standard (750 ml)',
                     1500 => 'Magnum (1.5 L)', 3000 => 'Jeroboam (3 L)');
our %SIZE_SHORT   = (375 => '375 ml', 750 => '750 ml', 1500 => '1.5 L', 3000 => '3 L');
our %STATUS_LABEL = (retail => 'Retail', in_bond => 'In bond', arriving => 'Arriving soon');
our %SYMBOL       = (bordeaux => 'bx', burgundy => 'bg', hock => 'hk', sparkling => 'sp');

# ---- database --------------------------------------------------------------
my $dbh;
sub dbh {
    return $dbh if $dbh;
    $dbh = DBI->connect($DSN, $DB_USER, $DB_PASS,
                        { RaiseError => 1, PrintError => 0, AutoCommit => 1,
                          sqlite_unicode => 1 });
    $dbh->do('PRAGMA foreign_keys = ON') if $DSN =~ /SQLite/;
    return $dbh;
}

# ---- formatting ------------------------------------------------------------
# Escape anything that came from the database (or the URL) before it goes into HTML.
sub h {
    my $s = shift // '';
    $s =~ s/&/&amp;/g;  $s =~ s/</&lt;/g;  $s =~ s/>/&gt;/g;
    $s =~ s/"/&quot;/g; $s =~ s/'/&#39;/g;
    return $s;
}

sub money {                       # 6480 (pence) -> "£64.80"
    my $s = sprintf '%.2f', shift() / 100;
    1 while $s =~ s/^(\d+)(\d{3})/$1,$2/;
    return "£$s";
}

my @MONTH = qw(January February March April May June July
               August September October November December);

sub fmt_date  {                   # "2026-10-14" -> "14 October 2026"
    my ($y, $m, $d) = split /-/, shift // '';
    return $y ? sprintf('%d %s %d', $d, $MONTH[$m - 1], $y) : '';
}
sub fmt_month {                   # "2024-03" -> "March 2024"
    my ($y, $m) = split /-/, shift // '';
    return $m ? "$MONTH[$m - 1] $y" : ($y // '');
}

# ---- page skeleton ---------------------------------------------------------
my $SYMBOLS;
sub symbols {                     # the shared <symbol> bottle shapes
    $SYMBOLS //= do {
        local $/;
        open my $fh, '<:encoding(UTF-8)', "$FindBin::Bin/symbols.svg" or die "symbols.svg: $!";
        <$fh>;
    };
}

sub page_start {
    my ($title, $css, $status) = @_;       # $css: one file name, or an array ref of them
    my $links = join "\n", map { qq{<link rel="stylesheet" href="/css/$_">} } (ref $css ? @$css : $css);
    binmode STDOUT, ':encoding(UTF-8)';
    print "Status: $status\r\n" if $status;
    print "Content-Type: text/html; charset=UTF-8\r\n\r\n";
    my $t = h($title);
    print <<"HTML";
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<title>$t</title>
<link rel="preconnect" href="https://fonts.googleapis.com">
<link href="https://fonts.googleapis.com/css2?family=Fraunces:opsz,wght\@9..144,500;9..144,700&family=Karla:wght\@400;600&display=swap" rel="stylesheet">
$links
</head>
<body>
@{[ symbols() ]}
HTML
}

sub page_end { print "</body>\n</html>\n" }

1;
