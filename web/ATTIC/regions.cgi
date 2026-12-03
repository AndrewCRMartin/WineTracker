#!/usr/bin/perl
use strict;
use FindBin qw( $RealBin );
use lib $RealBin;
use CGI;
use DBI;
use HTML;
use config;

my $cgi = new CGI;
print $cgi->header();
$::dbh = DBI->connect($config::dbsource);
# $::url = $::cgi->self_url;

my $nRows=0;
my $nCols=0;
my @data=();

HTML::PrintHeader();
my $sql = HTML::ReadSQL("listregions.sql");
my ($nRows, $nCols, $fields, @data) = HTML::RunSQL($sql);

my @headings = HTML::CreateHeadings($fields);

HTML::PrintTableHeader(@headings);
PrintLinkRows($nRows, $nCols, @data);
HTML::PrintTableFooter();
HTML::PrintFooter();


sub PrintLinkRows
{
    my($nRows, $nCols, @data) = @_;
    
    for(my $row=0; $row<$nRows; $row++)
    {
        PrintLinkRow($row, $nCols, @data);
    }
}

sub PrintLinkRow
{
    my($row, $nCols, @data) = @_;

    print "<tr>\n";
    for(my $col=0; $col<$nCols; $col++)
    {
        PrintLinkCell("region.cgi", $data[$row][$col]);
    }
    print("\n</tr>\n");
}

sub PrintLinkCell
{
    my($cgiscript,$data) = @_;
    print "<td><a href=\"$cgiscript?region=$data\">$data</a></td>";
}



