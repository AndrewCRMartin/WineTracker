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

my $region = $cgi->param("region");

HTML::PrintHeader();
my $sql = HTML::ReadSQL("regiontable.sql");
my ($nRows, $nCols, $fields, @data) = HTML::RunSQL($sql, ($region));

my @headings = HTML::CreateHeadings($fields);

HTML::PrintTableHeader(@headings);
HTML::PrintRows($nRows, $nCols, @data);

HTML::PrintTableFooter();
HTML::PrintFooter();

